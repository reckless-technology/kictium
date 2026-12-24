/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// The PCB editor's side of the local history: the board's file text kept up to date between saves, a slice at a time
// while the editor is at rest, and handed to the history's pool thread instead of formatting the board at each save.

#include <pcb_edit_frame.h>

#include <chrono>
#include <cstdio>
#include <optional>
#include <string>

#include <wx/debug.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/log.h>

#include <advanced_config.h>
#include <board.h>
#include <board_history_text.h>
#include <io/kicad/kicad_io_utils.h>
#include <local_history.h>
#include <router/pns_router.h>
#include <router/router_tool.h>
#include <thread_pool.h>
#include <tool/tool_manager.h>
#include <tools/zone_filler_tool.h>


/**
 * The local history's work on the interface thread, for anyone who wants to see it:
 * WXTRACE=KICAD_HISTORY_SLICES (with KICAD_ENABLE_WXTRACE=1 in a release build).  One line per slice of bringing the
 * kept text up to date (history-slice), per list of the items' pieces prepared for the next save (history-prepare), per
 * answer of the board's saver (history-save) and per check of an explicit save (history-check), each stamped with the
 * monotonic clock in nanoseconds; durations are in microseconds, a slice's both as wall time and as the interface
 * thread's processor time.
 */
static const wxChar* const traceHistorySlices = wxT( "KICAD_HISTORY_SLICES" );


namespace
{
long long monotonicNanoseconds()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch() )
            .count();
}


/// The processor time the calling thread has used, in nanoseconds; -1 where it cannot be read.
long long threadProcessorNanoseconds();


KICAD_FORMAT::FORMAT_MODE boardFileFormatMode()
{
    // As PRETTIFIED_FILE_OUTPUTFORMATTER chooses it for the saved file
    return ADVANCED_CFG::GetCfg().m_CompactSave ? KICAD_FORMAT::FORMAT_MODE::COMPACT_TEXT_PROPERTIES
                                                : KICAD_FORMAT::FORMAT_MODE::NORMAL;
}
} // namespace


bool PCB_EDIT_FRAME::isChangingItemsInPlace() const
{
    TOOL_MANAGER* manager = GetToolManager();

    if( !manager )
        return false;

    ROUTER_TOOL* routerTool = manager->GetTool<ROUTER_TOOL>();

    if( routerTool && manager->GetCurrentTool() == routerTool && routerTool->Router() )
    {
        // Routing a track keeps what it fixes in the router's own world until the route ends, and its commit then
        // changes the board inside one event, so between events the board is as last committed.  Dragging moves
        // items in place, and so does a drag that has blocked undo but not yet begun.
        const PNS::ROUTER::RouterState state = routerTool->Router()->GetState();
        const bool                     isOnlyByCommits =
                state == PNS::ROUTER::ROUTE_TRACK || ( state == PNS::ROUTER::IDLE && !UndoRedoBlocked() );

        if( isOnlyByCommits )
        {
            ZONE_FILLER_TOOL* zoneFillerTool = manager->GetTool<ZONE_FILLER_TOOL>();
            return zoneFillerTool && zoneFillerTool->IsBusy();
        }
    }

    return interactiveOperationInProgress();
}


void PCB_EDIT_FRAME::makeHistoryText()
{
    m_historyText.reset();
    m_historyHandOver = std::make_unique<HISTORY_HAND_OVER>();

    // A check still running for the board before reports to a flag no one reads
    m_isHistoryTextWrong = std::make_shared<std::atomic<bool>>( false );

    if( GetBoard() )
        m_historyText = std::make_unique<BOARD_HISTORY_TEXT>( *GetBoard() );
}


void PCB_EDIT_FRAME::onIdleHistoryText( wxIdleEvent& aEvent )
{
    aEvent.Skip();

    if( !m_historyText || m_isClosing )
        return;

    if( m_isHistoryTextWrong && m_isHistoryTextWrong->exchange( false ) )
    {
        // The check of an explicit save has traced the difference; the history took the saved file itself
        m_historyText->InvalidateAll();

#ifdef DEBUG
        wxFAIL_MSG( wxT( "The local history's kept board text differed from the saved file (trace "
                         "KICAD_HISTORY_SLICES)" ) );
#endif
    }

    if( !m_historyText->IsStarted() || m_historyText->IsSnapshotPrepared() )
        return;

    // A modal or quasi-modal dialog disables the frame; it may hold items it changes in place until its OK
    if( !IsEnabled() )
        return;

    if( isChangingItemsInPlace() )
    {
        // A footprint formatted in parts may be one the tool is changing: it starts again once the tool is done
        m_historyText->RestartPartialFootprint();
        return;
    }

    const bool isTraced = wxLog::IsAllowedTraceMask( traceHistorySlices );

    if( m_historyText->IsCaughtUp() )
    {
        if( ADVANCED_CFG::GetCfg().m_HistoryTextCheckEachEdit )
            checkHistoryTextAgainstWholeFormat();

        // Caught up: list the items' pieces for the next save now, a slice of its own, so the save need not
        const long long startPrepare = isTraced ? monotonicNanoseconds() : 0;

        m_historyText->PrepareSnapshot();

        if( isTraced )
        {
            wxLogTrace( traceHistorySlices, wxS( "history-prepare %lld wall %lld" ), startPrepare,
                        ( monotonicNanoseconds() - startPrepare ) / 1000 );
        }

        return;
    }

    // Each item is timed too while the slices are traced, so that a slice that waited names what it was formatting
    m_historyText->SetProcessorClock( isTraced ? &threadProcessorNanoseconds : nullptr );

    const long long                     startWall = isTraced ? monotonicNanoseconds() : 0;
    const long long                     startProcessor = isTraced ? threadProcessorNanoseconds() : 0;
    const BOARD_HISTORY_TEXT::COUNTERS  before = m_historyText->GetCounters();
    const bool                          isCaughtUp = m_historyText->CatchUp( HISTORY_SLICE_BUDGET );
    const BOARD_HISTORY_TEXT::COUNTERS& after = m_historyText->GetCounters();

    if( isTraced )
    {
        const long long endProcessor = threadProcessorNanoseconds();
        const long long endWall = monotonicNanoseconds();

        wxLogTrace( traceHistorySlices,
                    wxS( "history-slice %lld wall %lld cpu %lld items %llu steps %llu dirty %zu caught-up %d" ),
                    startWall, ( endWall - startWall ) / 1000,
                    startProcessor >= 0 ? ( endProcessor - startProcessor ) / 1000 : -1LL,
                    static_cast<unsigned long long>( after.m_itemsFormatted - before.m_itemsFormatted ),
                    static_cast<unsigned long long>( after.m_footprintSteps - before.m_footprintSteps ),
                    m_historyText->GetDirtyCount(), isCaughtUp ? 1 : 0 );

        for( const BOARD_HISTORY_TEXT::SLOW_ITEM& slow : m_historyText->TakeSlowItems() )
        {
            wxLogTrace( traceHistorySlices, wxS( "history-slow-item %s wall %lld cpu %lld fill-points %d" ),
                        slow.m_class, slow.m_wallNs / 1000, slow.m_processorNs / 1000, slow.m_fillPoints );
        }
    }

    // Caught up, the next idle event prepares the snapshot
    aEvent.RequestMore();
}


HISTORY_SAVER_RESULT PCB_EDIT_FRAME::saveBoardToHistory( const wxString&                 aProjectPath,
                                                         std::vector<HISTORY_FILE_DATA>& aFileData, bool aMustComplete )
{
    const long long start = monotonicNanoseconds();

    auto answer = [&]( HISTORY_SAVER_RESULT aResult, const char* aHow )
    {
        wxLogTrace( traceHistorySlices, wxS( "history-save %lld %s wall %lld" ), start, aHow,
                    ( monotonicNanoseconds() - start ) / 1000 );

        return aResult;
    };

    BOARD*   board = GetBoard();
    wxString relativePath;

    if( !board || !board->GetHistoryRelativePath( aProjectPath, relativePath ) )
        return answer( HISTORY_SAVER_RESULT::NothingToSave, "no-history-path" );

    if( !m_historyText )
        return answer( board->SaveToHistory( aProjectPath, aFileData, aMustComplete ), "whole" );

    HISTORY_FILE_DATA entry;
    entry.relativePath = relativePath;

    // The explicit save of this board has just written the file: the file is the snapshot, byte for byte, and the
    // board is not formatted a second time.  A save that must complete always reaches the history's task.
    if( !m_historySavedFile.IsEmpty() )
    {
        entry.sourcePath = m_historySavedFile;
        m_historyHandOver->Record( entry, m_historyText->GetChangeCount() );
        aFileData.push_back( std::move( entry ) );

        return answer( HISTORY_SAVER_RESULT::Produced, "saved-file" );
    }

    // Every change the kept text hears moves its count, so an equal count is an unchanged board, if the history stored
    // the last hand-over: a cycle dropped (another saver was not ready) or a commit that failed leaves it unstored, and
    // the board is offered again
    if( m_historyHandOver->IsStored( m_historyText->GetChangeCount() ) )
    {
        return answer( HISTORY_SAVER_RESULT::NothingToSave, "unchanged" );
    }

    if( !m_historyText->IsStarted() )
    {
        // Not modified since it was loaded: its file is the board, and the pool task reads it
        wxFileName file( board->GetFileName() );

        if( !IsContentModified() && file.FileExists() )
        {
            entry.sourcePath = file.GetFullPath();
            aFileData.push_back( std::move( entry ) );
            return answer( HISTORY_SAVER_RESULT::Produced, "loaded-file" );
        }

        // Modified, yet the editor was never told: keep the text from now
        m_historyText->Start();
    }

    if( !m_historyText->IsCaughtUp() )
    {
        if( !aMustComplete )
            return answer( HISTORY_SAVER_RESULT::NotReady, "not-ready" );

        // Another editor's explicit save, with this board modified since its own: a commanded wait
        m_historyText->CatchUpFully();
    }

    std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> snapshot = m_historyText->TakeSnapshot();

    if( !snapshot && aMustComplete )
    {
        // The snapshot found the board state changed and emptied the text
        m_historyText->CatchUpFully();
        snapshot = m_historyText->TakeSnapshot();
    }

    if( !snapshot )
    {
        if( !aMustComplete )
            return answer( HISTORY_SAVER_RESULT::NotReady, "not-ready" );

        return answer( board->SaveToHistory( aProjectPath, aFileData, aMustComplete ), "whole" );
    }

    m_historyHandOver->Record( entry, snapshot->m_changeCount );
    entry.pieces.push_back( BOARD_HISTORY_TEXT::MakeHistoryPiece( std::move( *snapshot ) ) );
    entry.prettify = true;
    entry.formatMode = boardFileFormatMode();
    aFileData.push_back( std::move( entry ) );

    return answer( HISTORY_SAVER_RESULT::Produced, "snapshot" );
}


void PCB_EDIT_FRAME::checkHistoryTextAgainstFile( const wxString& aFileName )
{
    if( !m_historyText || !m_historyText->IsStarted() )
        return;

    const long long start = monotonicNanoseconds();

    // Catching up here would add to the save's wait what the idle slices do anyway; the next save checks
    if( !m_historyText->IsCaughtUp() )
    {
        wxLogTrace( traceHistorySlices, wxS( "history-check %lld skipped dirty %zu" ), start,
                    m_historyText->GetDirtyCount() );
        return;
    }

    std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> snapshot = m_historyText->TakeSnapshot();

    if( !snapshot )
    {
        wxLogTrace( traceHistorySlices, wxS( "history-check %lld skipped emptied" ), start );
        return;
    }

    wxLogTrace( traceHistorySlices, wxS( "history-check %lld started wall %lld" ), start,
                ( monotonicNanoseconds() - start ) / 1000 );

    GetKiCadThreadPool().detach_task(
            [snapshot = std::move( *snapshot ), path = aFileName.ToStdWstring(), mode = boardFileFormatMode(),
             isWrong = m_isHistoryTextWrong]()
            {
                // The bytes the save wrote, CRLF on Windows: plain joined text would differ at every line (#615)
                const std::string text = snapshot.FileBytes( mode );

                std::string saved;
                wxFFile     file( wxString( path ), wxT( "rb" ) );

                if( !file.IsOpened() || file.Length() < 0 )
                {
                    wxLogTrace( traceHistorySlices, wxS( "history-check %lld unreadable" ), monotonicNanoseconds() );
                    return;
                }

                saved.resize( static_cast<size_t>( file.Length() ) );

                if( !saved.empty() && file.Read( saved.data(), saved.size() ) != saved.size() )
                {
                    wxLogTrace( traceHistorySlices, wxS( "history-check %lld unreadable" ), monotonicNanoseconds() );
                    return;
                }

                std::optional<BOARD_HISTORY_TEXT::TEXT_DIFFERENCE> difference =
                        BOARD_HISTORY_TEXT::FirstDifference( text, saved );

                if( !difference )
                {
                    wxLogTrace( traceHistorySlices, wxS( "history-check %lld equal %zu" ), monotonicNanoseconds(),
                                saved.size() );
                    return;
                }

                wxLogTrace( traceHistorySlices, wxS( "history-check %lld differs at %zu kept %zu saved %zu near '%s'" ),
                            monotonicNanoseconds(), difference->m_offset, difference->m_keptSize,
                            difference->m_otherSize, wxString::FromUTF8( difference->m_near ) );

                isWrong->store( true, std::memory_order_release );
            } );
}


void PCB_EDIT_FRAME::checkHistoryTextAgainstWholeFormat()
{
    const uint64_t changeCount = m_historyText->GetChangeCount();

    if( m_historyTextCheckedChangeCount == changeCount )
        return;

    m_historyTextCheckedChangeCount = changeCount;

    std::optional<BOARD_HISTORY_TEXT::TEXT_DIFFERENCE> difference = m_historyText->CompareWithWholeFormat();

    if( !difference )
        return;

    // One line on stderr, which a release build keeps (a trace would be compiled out): the UI suite fails a case whose
    // editor printed it (#897). The excerpt is the board's own text, escaped onto one line and bounded in length.
    std::fprintf( stderr,
                  "kictium: history text differs from a fresh format at byte %zu (kept %zu, fresh %zu) near '%s'\n",
                  difference->m_offset, difference->m_keptSize, difference->m_otherSize, difference->m_near.c_str() );
    std::fflush( stderr );

    m_historyText->InvalidateAll();

#ifdef DEBUG
    wxFAIL_MSG( wxT( "The local history's kept board text differed from a fresh format (see stderr)" ) );
#endif
}


// Last, so that no macro of <windows.h> reaches the code above
#ifdef _WIN32
#include <windows.h>

namespace
{
long long threadProcessorNanoseconds()
{
    FILETIME creation, exit, kernel, user;

    if( !GetThreadTimes( GetCurrentThread(), &creation, &exit, &kernel, &user ) )
        return -1;

    auto hundreds = []( const FILETIME& aTime )
    {
        return static_cast<long long>( ( static_cast<unsigned long long>( aTime.dwHighDateTime ) << 32 )
                                       | aTime.dwLowDateTime );
    };

    return ( hundreds( kernel ) + hundreds( user ) ) * 100;
}
} // namespace
#else
#include <time.h>

namespace
{
long long threadProcessorNanoseconds()
{
    timespec now;

    if( clock_gettime( CLOCK_THREAD_CPUTIME_ID, &now ) != 0 )
        return -1;

    return static_cast<long long>( now.tv_sec ) * 1000000000LL + now.tv_nsec;
}
} // namespace
#endif

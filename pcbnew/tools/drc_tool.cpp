/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <algorithm>
#include <memory>

#include <pcb_edit_frame.h>
#include <tool/tool_manager.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_tool_base.h>
#include <tools/zone_filler_tool.h>
#include <tools/pcb_selection_tool.h>
#include <tools/drc_tool.h>
#include <kiface_base.h>
#include <dialog_drc.h>
#include <dialog_design_rule_check.h>
#include <confirm.h>
#include <wx/filename.h>
#include <wx/utils.h>
#include <optional>
#include <unordered_set>
#include <view/view.h>
#include <pcb_draw_panel_gal.h>
#include <drc/drc_check_settings.h>
#include <drc/drc_report.h>
#include <widgets/messages_pane.h>
#include <widgets/pcb_messages_source.h>
#include <widgets/wx_progress_reporters.h>
#include <wildcards_and_files_ext.h>
#include <ki_exception.h>
#include <footprint.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <progress_reporter.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <netlist_reader/pcb_netlist.h>
#include <macros.h>
#include <dialog_exchange_footprints.h>
#include <pcbnew_settings.h>
#include <gal/painter.h>
#include <pcb_painter.h>
#include <widgets/pcb_drc_run_box.h>
#include <pgm_base.h>
#include <wx/app.h>
#include <wx/event.h>
#include <wx/evtloop.h>
#include <wx/statusbr.h>
#include <wx/timer.h>
#include <zone.h>


DRC_TOOL::DRC_TOOL() :
        PCB_TOOL_BASE( DRC_TOOL_NAME ),
        m_editFrame( nullptr ),
        m_pcb( nullptr ),
        m_drcDialog( nullptr ),
        m_drcRunning( false )
{
}


DRC_TOOL::~DRC_TOOL()
{
    if( m_onlineTimer )
        m_onlineTimer->Stop();
}


void DRC_TOOL::Reset( RESET_REASON aReason )
{
    m_editFrame = getEditFrame<PCB_EDIT_FRAME>();

    // A new model has its own rules and its own items: nothing pending is about it, and the engine reads the rules again
    if( aReason == MODEL_RELOAD || m_pcb != m_editFrame->GetBoard() )
    {
        if( m_onlineTimer )
            m_onlineTimer->Stop();

        m_onlinePending.Clear();
        m_isOnlineEngineStale = true;
    }

    if( m_pcb != m_editFrame->GetBoard() )
    {
        if( m_drcDialog )
            DestroyDRCDialog();

        m_pcb = m_editFrame->GetBoard();
        m_drcEngine = m_pcb->GetDesignSettings().m_DRCEngine;
    }
}


void DRC_TOOL::ShowDRCDialog( wxWindow* aParent )
{
    bool show_dlg_modal = true;

    // the dialog needs a parent frame. if it is not specified, this is the PCB editor frame
    // specified in DRC_TOOL class.
    if( !aParent )
    {
        // if any parent is specified, the dialog is modal.
        // if this is the default PCB editor frame, it is not modal
        show_dlg_modal = false;
        aParent = m_editFrame;
    }

    Activate();
    m_toolMgr->RunAction( ACTIONS::selectionClear );

    if( !m_drcDialog )
    {
        m_drcDialog = new DIALOG_DRC( m_editFrame, aParent );
        updatePointers( false );

        if( show_dlg_modal )
            m_drcDialog->ShowModal();
        else
            m_drcDialog->Show( true );
    }
    else // The dialog is just not visible (because the user has double clicked on an error item)
    {
        updatePointers( false );
        m_drcDialog->Show( true );
    }
}


int DRC_TOOL::ShowDRCDialog( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    ShowDRCDialog( nullptr );
    return 0;
}


bool DRC_TOOL::IsDRCDialogShown()
{
    if( m_drcDialog )
        return m_drcDialog->IsShownOnScreen();

    return false;
}


void DRC_TOOL::DestroyDRCDialog()
{
    if( m_drcDialog )
    {
        m_drcDialog->Destroy();
        m_drcDialog = nullptr;
    }
}


void DRC_TOOL::RunTests( PROGRESS_REPORTER* aProgressReporter, bool aRefillZones,
                         bool aReportAllTrackErrors, bool aTestFootprints )
{
    // One at a time, please.
    // Note that the main GUI entry points to get here are blocked, so this is really an
    // insurance policy and as such we make no attempts to queue up the DRC run or anything.
    if( m_drcRunning )
        return;

    ZONE_FILLER_TOOL* zoneFiller = m_toolMgr->GetTool<ZONE_FILLER_TOOL>();
    BOARD_COMMIT      commit( m_editFrame );
    NETLIST           netlist;
    bool              netlistFetched = false;

    // Hold the disabler at function scope so it survives for the entire DRC run. A bare
    // wxWindowDisabler on the following if-body would be a scopeless temporary destroyed at
    // the end of the statement and disable nothing.
    std::unique_ptr<wxWindowDisabler> disabler;

    if( m_drcDialog )
        disabler = std::make_unique<wxWindowDisabler>( /* except: */ m_drcDialog );

    m_drcRunning = true;
    m_drcEngine->SetSchematicNetlist( nullptr );

    // The window the zone filler's progress belongs to: the old dialog when one is up, else the editor
    wxWindow* parent = m_drcDialog ? static_cast<wxWindow*>( m_drcDialog ) : static_cast<wxWindow*>( m_editFrame );

    if( aRefillZones )
    {
        aProgressReporter->AdvancePhase( _( "Refilling all zones..." ) );

        zoneFiller->FillAllZones( parent, aProgressReporter );
    }

    m_drcEngine->SetDrawingSheet( m_editFrame->GetCanvas()->GetDrawingSheet() );

    if( aTestFootprints && !Kiface().IsSingle() )
    {
        if( m_editFrame->FetchNetlistFromSchematic( netlist, _( "Schematic parity tests require a "
                                                                "fully annotated schematic." ) ) )
        {
            netlistFetched = true;
            m_drcEngine->SetSchematicNetlist( &netlist );
        }

        if( m_drcDialog )
            m_drcDialog->Raise();
    }

    m_drcEngine->SetProgressReporter( aProgressReporter );

    m_drcEngine->SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos, int aLayer,
                 const std::function<void( PCB_MARKER* )>& aPathGenerator )
            {
                PCB_MARKER* marker = new PCB_MARKER( aItem, aPos, aLayer );
                aPathGenerator( marker );
                commit.Add( marker );
            } );

    m_drcEngine->RunTests( m_editFrame->GetUserUnits(), aReportAllTrackErrors, aTestFootprints,
                           &commit );

    m_drcEngine->SetSchematicNetlist( nullptr );
    m_drcEngine->SetProgressReporter( nullptr );
    m_drcEngine->ClearViolationHandler();

    if( m_drcDialog )
    {
        m_drcDialog->SetDrcRun();

        if( aTestFootprints && netlistFetched )
            m_drcDialog->SetFootprintTestsRun();
    }

    commit.Push( _( "DRC" ), SKIP_UNDO | SKIP_SET_DIRTY );

    m_drcRunning = false;

    m_editFrame->ShowSolderMask();

    // update the m_drcDialog listboxes
    updatePointers( aProgressReporter->IsCancelled() );
}


void DRC_TOOL::updatePointers( bool aDRCWasCancelled )
{
    // update my pointers, m_editFrame is the only unchangeable one
    m_pcb = m_editFrame->GetBoard();

    m_editFrame->ResolveDRCExclusions( aDRCWasCancelled );

    if( m_drcDialog )
        m_drcDialog->UpdateData();
}


int DRC_TOOL::PrevMarker( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    stepMarker( -1 );
    return 0;
}


int DRC_TOOL::NextMarker( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    stepMarker( 1 );
    return 0;
}


void DRC_TOOL::stepMarker( int aStep )
{
    std::vector<PCB_MARKER*> markers;

    for( PCB_MARKER* marker : m_editFrame->GetBoard()->Markers() )
    {
        if( marker->GetMarkerType() == MARKER_BASE::MARKER_DRC && !marker->IsExcluded() && marker->GetRCItem() )
            markers.push_back( marker );
    }

    if( markers.empty() )
        return;

    int last = -1;

    for( size_t index = 0; index < markers.size(); ++index )
    {
        if( markers[index]->m_Uuid == m_lastMarkerId )
            last = static_cast<int>( index );
    }

    int count = static_cast<int>( markers.size() );
    int next = last < 0 ? ( aStep > 0 ? 0 : count - 1 ) : ( last + aStep + count ) % count;

    m_lastMarkerId = markers[next]->m_Uuid;

    if( PCB_MESSAGES_SOURCE* source = m_editFrame->GetMessagesSource() )
        source->ShowViolation( m_lastMarkerId );
}


int DRC_TOOL::CrossProbe( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    if( m_drcDialog && m_drcDialog->IsShownOnScreen() )
    {
        PCB_SELECTION_TOOL* selectionTool = m_toolMgr->GetTool<PCB_SELECTION_TOOL>();
        PCB_SELECTION&      selection = selectionTool->GetSelection();

        if( selection.GetSize() == 1 && selection.Front()->Type() == PCB_MARKER_T )
            m_drcDialog->SelectMarker( static_cast<PCB_MARKER*>( selection.Front() ) );
    }

    return 0;
}


void DRC_TOOL::CrossProbe( const PCB_MARKER* aMarker )
{
    // A double-click on a marker: the violation is in the Messages panel now, not in a dialog
    m_editFrame->ShowMessagesPanel();

    if( PCB_MESSAGES_SOURCE* source = m_editFrame->GetMessagesSource() )
        source->ShowViolation( aMarker->m_Uuid );
}


int DRC_TOOL::ExcludeMarker( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    if( m_drcDialog )
        m_drcDialog->ExcludeMarker();

    return 0;
}


int DRC_TOOL::ShowCheckerDialog( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    Activate();

    DIALOG_DESIGN_RULE_CHECK dialog( m_editFrame );

    if( dialog.ShowQuasiModal() == DIALOG_DESIGN_RULE_CHECK::RUN_CHECK )
        RunBatch( DRC_BATCH_OPTIONS::FromSettings( m_editFrame->GetPcbNewSettings() ) );

    m_editFrame->GetCanvas()->SetFocus();
    return 0;
}


int DRC_TOOL::CompileDRC( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    RunBatch( DRC_BATCH_OPTIONS::FromSettings( m_editFrame->GetPcbNewSettings() ) );
    return 0;
}


int DRC_TOOL::ResetErrorMarkers( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    if( m_drcRunning )
        return 0;

    deleteMarkers( false );

    m_editFrame->GetCanvas()->Refresh();
    return 0;
}


int DRC_TOOL::BrowseViolations( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    m_editFrame->ShowMessagesPanel();

    if( MESSAGES_PANE* pane = m_editFrame->GetMessagesPane(); pane && pane->GetRowCount() > 0 )
    {
        if( pane->GetSelectedRow() < 0 )
            pane->SelectRow( 0 );
    }

    return 0;
}


void DRC_TOOL::deleteMarkers( bool aIncludeExclusions )
{
    std::vector<PCB_MARKER*> doomed;

    for( PCB_MARKER* marker : m_editFrame->GetBoard()->Markers() )
    {
        if( marker->GetSeverity() != RPT_SEVERITY_EXCLUSION || aIncludeExclusions )
            doomed.push_back( marker );
    }

    if( doomed.empty() )
        return;

    // The selection and the undo lists must not keep what is about to be freed
    m_toolMgr->RunAction( ACTIONS::selectionClear );

    std::unordered_set<const EDA_ITEM*> freed( doomed.begin(), doomed.end() );
    m_editFrame->ForgetUndoItems( freed );

    KIGFX::VIEW* view = m_editFrame->GetCanvas()->GetView();

    for( PCB_MARKER* marker : doomed )
    {
        view->Remove( marker );
        m_editFrame->GetBoard()->Delete( marker );
    }

    // The overlay keeps the markers it draws until it is told: a repaint before the next idle would read freed ones
    m_editFrame->UpdateDrcOverlay();

    if( PCB_MESSAGES_SOURCE* source = m_editFrame->GetMessagesSource() )
        source->Refresh();
}


namespace
{
/// How long after the last commit the on-line check starts, so that a burst of commits is one run
constexpr int ONLINE_DEBOUNCE_MILLISECONDS = 150;

/// A run that lasts longer than this shows the box
constexpr int ONLINE_BOX_MILLISECONDS = 250;

/// How often a run looks for a click or Escape
constexpr int ONLINE_PUMP_MILLISECONDS = 25;

/// How often a run repaints its box and the status bar's Checking line
constexpr int ONLINE_REPAINT_MILLISECONDS = 100;

class ONLINE_TIMER : public wxTimer
{
public:
    explicit ONLINE_TIMER( std::function<void()> aOnTimer ) :
            m_onTimer( std::move( aOnTimer ) )
    {
    }

    void Notify() override { m_onTimer(); }

private:
    std::function<void()> m_onTimer;
};
} // namespace


bool DRC_TOOL::IsOnlineEnabled() const
{
    const PCBNEW_SETTINGS* settings = m_editFrame ? m_editFrame->GetPcbNewSettings() : nullptr;

    return settings && settings->m_OnlineDrc;
}


void DRC_TOOL::NoteBoardEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                              const std::vector<BOARD_ITEM*>& aChanged )
{
    // The engine's implicit rules point at the keepout areas they were made from, and the undo list frees a removed
    // one later: an edit to one has the rules made again before the next run evaluates them, switch on or off
    for( const std::vector<BOARD_ITEM*>* list : { &aAdded, &aRemoved, &aChanged } )
    {
        if( m_isOnlineEngineStale )
            break;

        m_isOnlineEngineStale = std::any_of( list->begin(), list->end(), &DRC_ENGINE::IsImplicitRuleSource );
    }

    if( !IsOnlineEnabled() )
        return;

    // Only ids are kept, for the items may be gone by the time the run starts
    if( !m_onlinePending.AddEdit( aAdded, aRemoved, aChanged ) )
        return;

    // A run in flight is about a board that has just changed under it: stop it and do it again with this edit too
    if( m_isOnlineRunning && m_onlineProgress )
    {
        m_isOnlineSuperseded = true;
        m_onlineProgress->RequestCancel();
        return;
    }

    armOnlineTimer();
}


void DRC_TOOL::RequestOnlineWholeBoard()
{
    if( !IsOnlineEnabled() )
        return;

    m_isOnlineEngineStale = true;
    m_onlinePending.AddWholeBoard();

    if( m_isOnlineRunning && m_onlineProgress )
    {
        m_isOnlineSuperseded = true;
        m_onlineProgress->RequestCancel();
        return;
    }

    armOnlineTimer();
}


void DRC_TOOL::armOnlineTimer()
{
    if( !m_onlineTimer )
        m_onlineTimer = std::make_unique<ONLINE_TIMER>(
                [this]()
                {
                    RunOnlinePending();
                } );

    // Restarting it is what coalesces a burst: the run starts when the commits stop
    m_onlineTimer->Start( ONLINE_DEBOUNCE_MILLISECONDS, wxTIMER_ONE_SHOT );
}


void DRC_TOOL::CancelOnlineRun()
{
    if( m_isOnlineRunning && m_onlineProgress )
        m_onlineProgress->RequestCancel();
}


void DRC_TOOL::RunOnlinePending()
{
    if( m_onlineTimer )
        m_onlineTimer->Stop();

    if( m_isOnlineRunning || m_onlinePending.IsEmpty() )
        return;

    if( !IsOnlineEnabled() )
    {
        m_onlinePending.Clear();
        return;
    }

    ZONE_FILLER_TOOL* zoneFiller = m_toolMgr->GetTool<ZONE_FILLER_TOOL>();
    wxMouseState      mouse = wxGetMouseState();
    wxEventLoopBase*  activeLoop = wxEventLoopBase::GetActive();

    // Only from the main loop at rest: a timer also fires inside a modal dialog, a menu, another progress box or a
    // tool's wxYield(), whose callers hold items, commits and tool state that the run's marker commit would change
    // under them
    const bool isNestedLoop =
            !activeLoop || ( wxTheApp && activeLoop != wxTheApp->GetMainLoop() ) || activeLoop->IsYielding();

    // Never while something is being dragged or moved, or while a batch run or a fill has the board
    if( isNestedLoop || m_drcRunning || zoneFiller->IsBusy() || mouse.LeftIsDown() || mouse.RightIsDown()
        || mouse.MiddleIsDown() )
    {
        armOnlineTimer();
        return;
    }

    runOnline();
}


bool DRC_TOOL::runOnline()
{
    BOARD*                  board = m_editFrame->GetBoard();
    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( board->GetDesignSettings() );

    DRC_ONLINE_PENDING pending = m_onlinePending;
    m_onlinePending.Clear();

    if( codes.empty() || !m_drcEngine )
        return false;

    if( m_isOnlineEngineStale )
    {
        try
        {
            m_drcEngine->InitEngine( board->GetDesignRulesPath() );
        }
        catch( PARSE_ERROR& )
        {
            m_editFrame->SetStatusText( _( "On-line DRC stopped: could not compile custom design rules" ) );
            return false;
        }

        m_isOnlineEngineStale = false;
    }

    m_isOnlineSuperseded = false;
    m_isOnlineBoxShown = false;
    m_onlineViolations = 0;
    m_onlineRunStart = std::chrono::steady_clock::now();
    m_onlineLastPump = m_onlineRunStart;
    m_onlineLastRepaint = m_onlineRunStart;

    DRC_ONLINE_PROGRESS progress;
    DRC_ONLINE_RESULT   result;

    progress.SetNumPhases( static_cast<int>( m_drcEngine->GetTestProviders().size() ) );
    progress.SetRefreshHandler(
            [this, &progress]()
            {
                pumpOnlineRun( progress );
            } );

    {
        // The run in flight is this frame's progress: the guard ends it on every way out, so the tool never keeps a
        // pointer to a progress that is gone, nor a batch run and the next on-line run shut out
        ONLINE_RUN_GUARD runGuard( *this, progress );

        result = DRC_ONLINE_CHECK::Collect( board, *m_drcEngine, m_editFrame->GetUserUnits(), pending, codes, progress,
                                            [this]( int aCount )
                                            {
                                                m_onlineViolations = aCount;
                                            } );
    }

    replaceOnlineMarkers( result );

    if( PCB_DRC_RUN_BOX* box = m_editFrame->GetDrcRunBox(); box && box->SetShown( false ) )
        m_editFrame->GetCanvas()->GetView()->Update( box, KIGFX::REPAINT );

    // A run superseded by a newer edit is done again with that edit, so what it had not reached is not lost
    if( m_isOnlineSuperseded )
    {
        m_onlinePending.Merge( pending );
        m_editFrame->SetStatusText( wxEmptyString );
    }
    else if( result.m_error )
    {
        m_editFrame->SetStatusText( _( "On-line DRC incomplete: stopped by an error" ) );
    }
    else if( result.m_isIncomplete )
    {
        m_editFrame->SetStatusText( _( "On-line DRC incomplete: canceled" ) );
    }
    else if( m_isOnlineBoxShown )
    {
        m_editFrame->SetStatusText( wxEmptyString );
    }

    m_isOnlineBoxShown = false;

    m_editFrame->GetCanvas()->Refresh();

    // Reported only now, with the run over and its state put back: it was caught where it could not be handled
    if( result.m_error )
        Pgm().HandleException( result.m_error );

    if( !m_onlinePending.IsEmpty() )
        armOnlineTimer();

    return result.m_wasRun;
}


DRC_TOOL::ONLINE_RUN_GUARD::ONLINE_RUN_GUARD( DRC_TOOL& aTool, DRC_ONLINE_PROGRESS& aProgress ) :
        m_tool( aTool )
{
    m_tool.m_drcRunning = true;
    m_tool.m_isOnlineRunning = true;
    m_tool.m_onlineProgress = &aProgress;
}


DRC_TOOL::ONLINE_RUN_GUARD::~ONLINE_RUN_GUARD()
{
    m_tool.m_onlineProgress = nullptr;
    m_tool.m_isOnlineRunning = false;
    m_tool.m_drcRunning = false;
}


void DRC_TOOL::pumpOnlineRun( DRC_ONLINE_PROGRESS& aProgress )
{
    const auto now = std::chrono::steady_clock::now();

    auto millisecondsSince = [&]( const std::chrono::steady_clock::time_point& aThen )
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>( now - aThen ).count();
    };

    if( millisecondsSince( m_onlineLastPump ) < ONLINE_PUMP_MILLISECONDS )
        return;

    m_onlineLastPump = now;

    // No event is dispatched while the run holds the board: this is called from inside a provider, whose worker
    // tasks are reading the board, and an event loop here would run timers (the autosave among them), sockets and, on
    // Windows, every message from WM_USER up, against that board and the engine, and would hand any exception they
    // threw back into the provider.  The person's input stays in the system's queue, so a click or a key is the
    // person wanting the board back: the run stops, and the click is handled when the run has returned.  Escape is
    // Cancel.
    wxMouseState mouse = wxGetMouseState();

    if( mouse.LeftIsDown() || mouse.RightIsDown() || mouse.MiddleIsDown() || wxGetKeyState( WXK_ESCAPE ) )
    {
        aProgress.RequestCancel();
        return;
    }

    PCB_DRC_RUN_BOX* box = m_editFrame->GetDrcRunBox();

    if( box && millisecondsSince( m_onlineRunStart ) >= ONLINE_BOX_MILLISECONDS
        && ( !m_isOnlineBoxShown || millisecondsSince( m_onlineLastRepaint ) >= ONLINE_REPAINT_MILLISECONDS ) )
    {
        m_onlineLastRepaint = now;

        KIGFX::VIEW* view = m_editFrame->GetCanvas()->GetView();

        DRC_RUN_BOX_STATE state;
        state.violations = m_onlineViolations;
        state.checking = aProgress.GetPhaseText();
        state.fraction = aProgress.GetFraction();

        bool isChanged = box->SetShown( true );
        isChanged |= box->SetState( state );

        auto* settings = static_cast<KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );
        isChanged |= box->SetBackground( settings->GetBackgroundColor() );

        m_isOnlineBoxShown = true;
        m_editFrame->SetStatusText( BuildDrcCheckingLine( state.checking ) );

        // Painted now, by the canvas and the status bar themselves, rather than by events from the loop
        if( isChanged )
        {
            view->Update( box, KIGFX::REPAINT );
            m_editFrame->GetCanvas()->ForceRefresh();
        }

        if( wxStatusBar* statusBar = m_editFrame->GetStatusBar() )
            statusBar->Update();
    }
}


void DRC_TOOL::replaceOnlineMarkers( DRC_ONLINE_RESULT& aResult )
{
    BOARD*       board = m_editFrame->GetBoard();
    KIGFX::VIEW* view = m_editFrame->GetCanvas()->GetView();

    // Looked for now, by id: the run holds no pointer into the board
    std::vector<PCB_MARKER*> staleMarkers = DRC_ONLINE_CHECK::MarkersStillOnBoard( board, aResult.m_staleMarkerIds );
    aResult.m_staleMarkerIds.clear();

    if( !staleMarkers.empty() )
    {
        // The selection and the undo lists must not keep what is about to be freed
        PCB_SELECTION_TOOL* selectionTool = m_toolMgr->GetTool<PCB_SELECTION_TOOL>();
        bool                isMarkerSelected = false;

        for( EDA_ITEM* item : selectionTool->GetSelection() )
            isMarkerSelected = isMarkerSelected || item->Type() == PCB_MARKER_T;

        if( isMarkerSelected )
            m_toolMgr->RunAction( ACTIONS::selectionClear );

        std::unordered_set<const EDA_ITEM*> freed( staleMarkers.begin(), staleMarkers.end() );
        m_editFrame->ForgetUndoItems( freed );

        for( PCB_MARKER* marker : staleMarkers )
        {
            view->Remove( marker );
            board->Delete( marker );
        }
    }

    if( !aResult.m_newMarkers.empty() )
    {
        BOARD_COMMIT commit( m_editFrame );

        for( std::unique_ptr<PCB_MARKER>& marker : aResult.m_newMarkers )
            commit.Add( marker.release() );

        // The markers are the check's, not an edit: no undo step and the board is not made modified
        commit.Push( wxEmptyString, SKIP_UNDO | SKIP_SET_DIRTY );
        aResult.m_newMarkers.clear();
    }

    m_editFrame->UpdateDrcOverlay();

    if( PCB_MESSAGES_SOURCE* source = m_editFrame->GetMessagesSource() )
        source->Refresh();
}


void DRC_TOOL::RunBatch( const DRC_BATCH_OPTIONS& aOptions )
{
    ZONE_FILLER_TOOL* zoneFiller = m_toolMgr->GetTool<ZONE_FILLER_TOOL>();
    BOARD*            board = m_editFrame->GetBoard();

    if( m_drcRunning || zoneFiller->IsBusy() )
    {
        wxBell();
        return;
    }

    board->RecordDRCExclusions();

    // This is not the time to have stale or buggy rules.  Ensure they're up-to-date and that they at least parse.
    try
    {
        m_drcEngine->InitEngine( board->GetDesignRulesPath() );
    }
    catch( PARSE_ERROR& )
    {
        DisplayErrorMessage( m_editFrame, _( "DRC incomplete: could not compile custom design rules." ) );
        return;
    }

    if( !m_drcEngine->GetRejectedRules().empty() )
    {
        wxString details;

        for( const std::shared_ptr<DRC_RULE>& rule : m_drcEngine->GetRejectedRules() )
            details << wxString::Format( _( "Line %d: %s" ), rule->m_RejectedLine, rule->m_RejectedReason ) << '\n';

        DisplayErrorMessage( m_editFrame, _( "Some custom design rules were ignored. The other rules are in effect." ),
                             details );
    }

    deleteMarkers( true );

    bool isCancelled = false;

    {
        WX_PROGRESS_REPORTER reporter( m_editFrame, _( "Running Design Rule Check" ),
                                       static_cast<int>( m_drcEngine->GetTestProviders().size() ) + 2, PR_CAN_ABORT );

        m_drcEngine->SetViolationLimit( aOptions.m_violationLimit );

        RunTests( &reporter, aOptions.m_refillZones, aOptions.m_reportAllTrackErrors, aOptions.m_testParity );

        m_drcEngine->SetViolationLimit( std::nullopt );
        isCancelled = reporter.IsCancelled();
    }

    if( aOptions.m_createReportFile )
    {
        wxFileName reportName( board->GetFileName() );

        reportName.SetName( reportName.GetName() + wxS( "-drc" ) );
        reportName.SetExt( FILEEXT::ReportFileExtension );

        DRC_REPORT writer( board, m_editFrame->GetUserUnits(),
                           std::make_shared<DRC_ITEMS_PROVIDER>( board, MARKER_BASE::MARKER_DRC,
                                                                 MARKER_BASE::MARKER_DRAWING_SHEET ),
                           std::make_shared<DRC_ITEMS_PROVIDER>( board, MARKER_BASE::MARKER_RATSNEST ),
                           std::make_shared<DRC_ITEMS_PROVIDER>( board, MARKER_BASE::MARKER_PARITY ) );

        if( writer.WriteTextReport( reportName.GetFullPath() ) )
        {
            m_editFrame->SetStatusText(
                    wxString::Format( _( "Design rule check report written to %s" ), reportName.GetFullPath() ) );
        }
        else
        {
            DisplayError( m_editFrame,
                          wxString::Format( _( "Failed to create file '%s'." ), reportName.GetFullPath() ) );
        }
    }

    // Report only: the violations were found and written, and none stays on the board
    if( !aOptions.m_createViolations )
        deleteMarkers( false );

    if( isCancelled )
        m_editFrame->SetStatusText( _( "Design rule check canceled" ) );

    m_editFrame->GetCanvas()->Refresh();
    m_editFrame->ShowMessagesPanel();
}


wxString DRC_TOOL::FixDRCErrorMenuText( const std::shared_ptr<RC_ITEM>& aDRCItem )
{
    if( aDRCItem->GetErrorCode() == DRCE_LIB_FOOTPRINT_ISSUES )
    {
        return frame()->GetRunMenuCommandDescription( PCB_ACTIONS::showFootprintLibTable );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_LIB_FOOTPRINT_MISMATCH )
    {
        return frame()->GetRunMenuCommandDescription( PCB_ACTIONS::updateFootprint );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_FILTERS )
    {
        return frame()->GetRunMenuCommandDescription( PCB_ACTIONS::changeFootprint );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_SCHEMATIC_PARITY
                || aDRCItem->GetErrorCode() == DRCE_SCHEMATIC_FIELDS_PARITY
                || aDRCItem->GetErrorCode() == DRCE_MISSING_FOOTPRINT
                || aDRCItem->GetErrorCode() == DRCE_DUPLICATE_FOOTPRINT
                || aDRCItem->GetErrorCode() == DRCE_EXTRA_FOOTPRINT )
    {
        return frame()->GetRunMenuCommandDescription( PCB_ACTIONS::updatePcbFromSchematic );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_TYPE_MISMATCH
                || aDRCItem->GetErrorCode() == DRCE_FOOTPRINT )
    {
        return _( "Edit Footprint Properties..." );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_PADSTACK
                || aDRCItem->GetErrorCode() == DRCE_PADSTACK_INVALID )
    {
        return _( "Edit Pad Properties..." );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_TEXT_HEIGHT
                || aDRCItem->GetErrorCode() == DRCE_LINE_WIDTH
                || aDRCItem->GetErrorCode() == DRCE_MIRRORED_TEXT_ON_FRONT_LAYER
                || aDRCItem->GetErrorCode() == DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER )
    {
        BOARD_ITEM* item = m_pcb->ResolveItem( aDRCItem->GetMainItemID() );

        if( item && BaseType( item->Type() ) == PCB_DIMENSION_T )
            return _( "Edit Dimension Properties..." );
        else if( item && item->Type() == PCB_FIELD_T )
            return _( "Edit Field Properties..." );
        else if( item && item->Type() == PCB_SHAPE_T )
            return _( "Edit Graphic Properties..." );
        else
            return _( "Edit Text Properties..." );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_DANGLING_TRACK
                || aDRCItem->GetErrorCode() == DRCE_DANGLING_VIA )
    {
        return frame()->GetRunMenuCommandDescription( PCB_ACTIONS::cleanupTracksAndVias );
    }

    return wxEmptyString;
}


void DRC_TOOL::FixDRCError( const std::shared_ptr<RC_ITEM>& aDRCItem )
{
    if( aDRCItem->GetErrorCode() == DRCE_LIB_FOOTPRINT_ISSUES )
    {
        m_toolMgr->RunAction( PCB_ACTIONS::showFootprintLibTable );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_LIB_FOOTPRINT_MISMATCH
            || aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_FILTERS )
    {
        bool        updateMode = aDRCItem->GetErrorCode() == DRCE_LIB_FOOTPRINT_MISMATCH;
        BOARD_ITEM* item = m_pcb->ResolveItem( aDRCItem->GetMainItemID() );

        if( FOOTPRINT* footprint = dynamic_cast<FOOTPRINT*>( item ) )
        {
            DIALOG_EXCHANGE_FOOTPRINTS dialog( m_editFrame, footprint, updateMode, true );
            dialog.ShowQuasiModal();
        }
    }
    else if( aDRCItem->GetErrorCode() == DRCE_SCHEMATIC_PARITY
                || aDRCItem->GetErrorCode() == DRCE_SCHEMATIC_FIELDS_PARITY
                || aDRCItem->GetErrorCode() == DRCE_MISSING_FOOTPRINT
                || aDRCItem->GetErrorCode() == DRCE_DUPLICATE_FOOTPRINT
                || aDRCItem->GetErrorCode() == DRCE_EXTRA_FOOTPRINT )
    {
        m_toolMgr->RunAction( PCB_ACTIONS::updatePcbFromSchematic );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_TYPE_MISMATCH
                || aDRCItem->GetErrorCode() == DRCE_FOOTPRINT
                || aDRCItem->GetErrorCode() == DRCE_PADSTACK
                || aDRCItem->GetErrorCode() == DRCE_PADSTACK_INVALID
                || aDRCItem->GetErrorCode() == DRCE_TEXT_HEIGHT
                || aDRCItem->GetErrorCode() == DRCE_LINE_WIDTH
                || aDRCItem->GetErrorCode() == DRCE_MIRRORED_TEXT_ON_FRONT_LAYER
                || aDRCItem->GetErrorCode() == DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER)

    {
        BOARD_ITEM* item = m_pcb->ResolveItem( aDRCItem->GetMainItemID() );

        m_editFrame->OnEditItemRequest( item );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_DANGLING_TRACK
                || aDRCItem->GetErrorCode() == DRCE_DANGLING_VIA )
    {
        m_toolMgr->RunAction( PCB_ACTIONS::cleanupTracksAndVias );
    }
}


void DRC_TOOL::setTransitions()
{
    Go( &DRC_TOOL::ShowCheckerDialog, PCB_ACTIONS::runDRC.MakeEvent() );
    Go( &DRC_TOOL::CompileDRC, PCB_ACTIONS::compileDRC.MakeEvent() );
    Go( &DRC_TOOL::ResetErrorMarkers, PCB_ACTIONS::resetErrorMarkers.MakeEvent() );
    Go( &DRC_TOOL::BrowseViolations, PCB_ACTIONS::browseViolations.MakeEvent() );
    Go( &DRC_TOOL::PrevMarker,                 ACTIONS::prevMarker.MakeEvent() );
    Go( &DRC_TOOL::NextMarker,                 ACTIONS::nextMarker.MakeEvent() );
    Go( &DRC_TOOL::ExcludeMarker,              ACTIONS::excludeMarker.MakeEvent() );
    Go( &DRC_TOOL::CrossProbe,                 EVENTS::PointSelectedEvent );
    Go( &DRC_TOOL::CrossProbe,                 EVENTS::SelectedEvent );
}

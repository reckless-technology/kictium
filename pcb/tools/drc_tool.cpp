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
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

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
#include <drc/drc_check_board.h>
#include <drc/drc_check_settings.h>
#include <drc/drc_online_worker.h>
#include <tools/drc_online_cancel_key.h>
#include <kiplatform/ui.h>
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
#include <drc/drc_violation_index.h>
#include <netlist_reader/pcb_netlist.h>
#include <macros.h>
#include <dialog_exchange_footprints.h>
#include <pcbnew_settings.h>
#include <gal/graphics_abstraction_layer.h>
#include <gal/painter.h>
#include <pcb_painter.h>
#include <widgets/pcb_drc_run_box.h>
#include <pgm_base.h>
#include <wx/app.h>
#include <wx/event.h>
#include <wx/eventfilter.h>
#include <wx/evtloop.h>
#include <wx/intl.h>
#include <wx/log.h>
#include <wx/timer.h>
#include <wx/toplevel.h>
#include <zone.h>


namespace
{
/// How often the interface takes the worker's results and repaints the box while the worker is busy
constexpr int ONLINE_POLL_MILLISECONDS = 100;

/// A run that lasts longer than this shows the box
constexpr int ONLINE_BOX_MILLISECONDS = 250;

/// The box's bar moves at most this often
constexpr int ONLINE_BOX_REPAINT_MILLISECONDS = 250;

/// The trace of the on-line check (WXTRACE=KICAD_ONLINE_DRC with KICAD_ENABLE_WXTRACE): when the box shows and goes,
/// what each result published, and the on-line markers on the board after a publish or a batch run
const wxChar* const traceOnlineDrc = wxT( "KICAD_ONLINE_DRC" );

long long monotonicNanoseconds()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>( std::chrono::steady_clock::now().time_since_epoch() )
            .count();
}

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


/**
 * The box's Cancel, Escape and, on macOS, Command-period, while the box is shown (decision 48).  A click on the drawn
 * Cancel cancels the run and goes no further, nor does the release that follows it; every other click is the editor's
 * as usual.  A cancel key cancels the run and still does what it does in the editor.
 *
 * Command-period never reaches a wx event filter on macOS, because AppKit makes it the cancel: action before there is
 * a key-down for wx to report (#494).  The filter holds a native monitor for it instead, for as long as it is installed.
 */
class DRC_TOOL::ONLINE_CANCEL_FILTER : public wxEventFilter
{
public:
    explicit ONLINE_CANCEL_FILTER( DRC_TOOL& aTool ) :
            m_tool( aTool )
    {
        m_commandPeriodMonitor = KIPLATFORM::UI::AddCommandPeriodMonitor( m_tool.m_editFrame,
                                                                          [this]()
                                                                          {
                                                                              m_tool.CancelOnlineRun();
                                                                          } );
    }

    ~ONLINE_CANCEL_FILTER() override { KIPLATFORM::UI::RemoveCommandPeriodMonitor( m_commandPeriodMonitor ); }

    ONLINE_CANCEL_FILTER( const ONLINE_CANCEL_FILTER& ) = delete;
    ONLINE_CANCEL_FILTER& operator=( const ONLINE_CANCEL_FILTER& ) = delete;

    int FilterEvent( wxEvent& aEvent ) override
    {
        const wxEventType type = aEvent.GetEventType();

        if( type == wxEVT_LEFT_DOWN || type == wxEVT_LEFT_DCLICK )
        {
            if( isOnCancel( aEvent ) )
            {
                m_tool.CancelOnlineRun();
                m_isReleaseSwallowed = true;
                return Event_Processed;
            }
        }
        else if( type == wxEVT_LEFT_UP && m_isReleaseSwallowed )
        {
            m_isReleaseSwallowed = false;
            return Event_Processed;
        }
        else if( type == wxEVT_CHAR_HOOK || type == wxEVT_KEY_DOWN )
        {
            wxWindow* window = wxDynamicCast( aEvent.GetEventObject(), wxWindow );

            const wxKeyEvent& key = static_cast<wxKeyEvent&>( aEvent );

            if( window && wxGetTopLevelParent( window ) == m_tool.m_editFrame
                && IsOnlineDrcCancelKey( key.GetKeyCode() ) )
            {
                m_tool.CancelOnlineRun();
            }
        }

        return Event_Skip;
    }

private:
    bool isOnCancel( wxEvent& aEvent ) const
    {
        PCB_DRC_RUN_BOX*    box = m_tool.m_editFrame->GetDrcRunBox();
        EDA_DRAW_PANEL_GAL* canvas = m_tool.m_editFrame->GetCanvas();
        wxWindow*           window = wxDynamicCast( aEvent.GetEventObject(), wxWindow );

        // The canvas, or the drawing surface it holds
        if( !box || !canvas || !window || ( window != canvas && window->GetParent() != canvas ) )
            return false;

        wxPoint at =
                canvas->ScreenToClient( window->ClientToScreen( static_cast<wxMouseEvent&>( aEvent ).GetPosition() ) );

        return box->IsOnCancel( VECTOR2D( at.x, at.y ), canvas->GetView()->GetGAL()->GetScreenPixelSize() );
    }

    DRC_TOOL& m_tool;
    bool      m_isReleaseSwallowed = false;
    void*     m_commandPeriodMonitor = nullptr;
};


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
    if( m_onlinePollTimer )
        m_onlinePollTimer->Stop();

    if( m_onlineCancelFilter )
        wxEvtHandler::RemoveFilter( m_onlineCancelFilter.get() );

    // The only waits for the worker: each cancels its run and frees its copy of the board on its own thread
    m_onlineWorker.reset();
    reapRetiredWorkers( true );
}


void DRC_TOOL::Reset( RESET_REASON aReason )
{
    m_editFrame = getEditFrame<PCB_EDIT_FRAME>();

    if( aReason == SHUTDOWN )
    {
        // The frame is closing: nothing more is published, and the workers end here
        if( m_onlinePollTimer )
            m_onlinePollTimer->Stop();

        if( m_onlineCancelFilter )
        {
            wxEvtHandler::RemoveFilter( m_onlineCancelFilter.get() );
            m_onlineCancelFilter.reset();
        }

        m_isOnlineBoxShown = false;
        m_onlineWorker.reset();
        reapRetiredWorkers( true );
        m_isOnlineWorkerWanted = false;
        m_areOnlineSettingsStale = false;
    }
    else if( m_pcb != m_editFrame->GetBoard() )
    {
        // A new board has its own rules and its own items: the copy of the old one, and what it found, are dropped.
        // The worker for the new one starts at the next tick, once the frame has finished putting the board in place.
        retireOnlineWorker();
        m_isOnlineWorkerWanted = IsOnlineEnabled();
        m_areOnlineSettingsStale = false;
        m_isOnlineEngineStale = true;
        armOnlinePoll();
    }
    else if( aReason == MODEL_RELOAD && m_onlineWorker )
    {
        // The same board, with its project's settings read again (board setup, the rules editor's settings): the copy
        // takes them at the next tick, after whatever reloaded them has finished
        m_areOnlineSettingsStale = true;
        armOnlinePoll();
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


wxString DRC_TOOL::RunTests( PROGRESS_REPORTER* aProgressReporter, bool aRefillZones, bool aReportAllTrackErrors,
                             bool aTestFootprints )
{
    // One at a time, please.
    // Note that the main GUI entry points to get here are blocked, so this is really an
    // insurance policy and as such we make no attempts to queue up the DRC run or anything.
    if( m_drcRunning )
        return wxEmptyString;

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

    wxString failure;

    try
    {
        m_drcEngine->RunTests( m_editFrame->GetUserUnits(), aReportAllTrackErrors, aTestFootprints, &commit );
    }
    catch( ... )
    {
        // What was found before the failure stays on the board, and the run ends as a cancelled one does
        failure = DRC_ENGINE::DescribeFailure( std::current_exception() );
    }

    m_drcEngine->SetSchematicNetlist( nullptr );
    m_drcEngine->SetProgressReporter( nullptr );
    m_drcEngine->ClearViolationHandler();

    if( m_drcDialog && failure.empty() )
    {
        m_drcDialog->SetDrcRun();

        if( aTestFootprints && netlistFetched )
            m_drcDialog->SetFootprintTestsRun();
    }

    commit.Push( _( "DRC" ), SKIP_UNDO | SKIP_SET_DIRTY );

    m_drcRunning = false;

    m_editFrame->ShowSolderMask();

    // update the m_drcDialog listboxes
    updatePointers( aProgressReporter->IsCancelled() || !failure.empty() );

    return failure;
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
    SetViolationsExcluded( SelectedMarkers( m_toolMgr->GetTool<PCB_SELECTION_TOOL>()->GetSelection(), false ), true );
    return 0;
}


int DRC_TOOL::RemoveExclusion( const TOOL_EVENT& aEvent [[maybe_unused]] )
{
    SetViolationsExcluded( SelectedMarkers( m_toolMgr->GetTool<PCB_SELECTION_TOOL>()->GetSelection(), true ), false );
    return 0;
}


std::vector<PCB_MARKER*> DRC_TOOL::SelectedMarkers( const SELECTION& aSelection, bool aIsExcluded )
{
    std::vector<PCB_MARKER*> markers;

    for( EDA_ITEM* item : aSelection )
    {
        if( !item || item->Type() != PCB_MARKER_T )
            continue;

        PCB_MARKER* marker = static_cast<PCB_MARKER*>( item );

        if( DRC_VIOLATION_INDEX::RecordOf( marker ) && marker->IsExcluded() == aIsExcluded )
            markers.push_back( marker );
    }

    return markers;
}


std::vector<PCB_MARKER*> DRC_TOOL::ViolationsOf( const BOARD& aBoard, const SELECTION& aSelection )
{
    std::vector<PCB_MARKER*> markers;

    if( !aBoard.IsElementVisible( LAYER_DRC_ERROR ) )
        return markers;

    const DRC_VIOLATION_INDEX index( &aBoard, true );

    for( const EDA_ITEM* selected : aSelection )
    {
        const BOARD_ITEM* item = dynamic_cast<const BOARD_ITEM*>( selected );

        if( !item || item->Type() == PCB_MARKER_T )
            continue;

        for( PCB_MARKER* marker : index.MarkersForItem( item ) )
        {
            if( std::find( markers.begin(), markers.end(), marker ) == markers.end() )
                markers.push_back( marker );
        }
    }

    std::stable_partition( markers.begin(), markers.end(),
                           []( const PCB_MARKER* aMarker )
                           {
                               return !aMarker->IsExcluded();
                           } );

    return markers;
}


std::vector<PCB_MARKER*> DRC_TOOL::ChangeExclusions( BOARD& aBoard, const std::vector<PCB_MARKER*>& aMarkers,
                                                     bool aIsExcluded )
{
    std::vector<PCB_MARKER*> changed;
    bool                     isRatsnestChanged = false;

    for( PCB_MARKER* marker : aMarkers )
    {
        if( marker->IsExcluded() == aIsExcluded )
            continue;

        aBoard.SetMarkerExcluded( marker, aIsExcluded );
        changed.push_back( marker );
        isRatsnestChanged = isRatsnestChanged || marker->GetMarkerType() == MARKER_BASE::MARKER_RATSNEST;
    }

    // The line of an excluded missing connection is not drawn
    if( isRatsnestChanged )
        aBoard.UpdateRatsnestExclusions();

    return changed;
}


void DRC_TOOL::SetViolationsExcluded( const std::vector<PCB_MARKER*>& aMarkers, bool aIsExcluded )
{
    BOARD*                         board = m_editFrame->GetBoard();
    const std::vector<PCB_MARKER*> changed = ChangeExclusions( *board, aMarkers, aIsExcluded );

    if( changed.empty() )
        return;

    PCB_SELECTION_TOOL* selectionTool = m_toolMgr->GetTool<PCB_SELECTION_TOOL>();

    for( PCB_MARKER* marker : changed )
    {
        if( marker->GetMarkerType() == MARKER_BASE::MARKER_RATSNEST )
            continue;

        // An excluded marker is hidden unless DRC Exclusions are shown, and what is hidden must not stay selected
        if( marker->IsSelected() && !board->IsElementVisible( marker->GetColorLayer() ) )
            selectionTool->RemoveItemFromSel( marker );

        // The marker moves to another layer
        m_editFrame->GetCanvas()->GetView()->Update( marker );
    }

    m_editFrame->GetCanvas()->RedrawRatsnest();
    m_editFrame->UpdateDrcOverlay();

    if( PCB_MESSAGES_SOURCE* source = m_editFrame->GetMessagesSource() )
        source->Refresh();

    m_editFrame->GetCanvas()->Refresh();
    m_editFrame->OnModify();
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


bool DRC_TOOL::IsOnlineEnabled() const
{
    const PCBNEW_SETTINGS* settings = m_editFrame ? m_editFrame->GetPcbNewSettings() : nullptr;

    return settings && settings->m_OnlineDrc;
}


bool DRC_TOOL::IsOnlineRunning() const
{
    return m_onlineWorker && !m_onlineWorker->GetState().m_isSettled;
}


void DRC_TOOL::NoteBoardEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                              const std::vector<BOARD_ITEM*>& aChanged )
{
    auto isMarker = []( const BOARD_ITEM* aItem )
    {
        return aItem && aItem->Type() == PCB_MARKER_T;
    };

    // The markers a check puts on the board, this one's or a batch run's, are nothing the copy holds; and handing them
    // over would supersede the run in flight for nothing
    if( std::all_of( aAdded.begin(), aAdded.end(), isMarker )
        && std::all_of( aRemoved.begin(), aRemoved.end(), isMarker )
        && std::all_of( aChanged.begin(), aChanged.end(), isMarker ) )
    {
        return;
    }

    // The engine's implicit rules point at the keepout areas they were made from, and the undo list frees a removed
    // one later: an edit to one has the rules made again
    bool isRulesEdit = false;

    for( const std::vector<BOARD_ITEM*>* list : { &aAdded, &aRemoved, &aChanged } )
        isRulesEdit = isRulesEdit || std::any_of( list->begin(), list->end(), &DRC_ENGINE::IsImplicitRuleSource );

    if( !IsOnlineEnabled() )
    {
        m_isOnlineEngineStale = m_isOnlineEngineStale || isRulesEdit;

        // Switched off: the copy, which can be as large as the board, is let go
        retireOnlineWorker();
        m_isOnlineWorkerWanted = false;
        return;
    }

    // Only ids are kept in a scope, for the items may be gone by the time the run starts
    DRC_ONLINE_PENDING scope;
    scope.AddEdit( aAdded, aRemoved, aChanged );

    // Reading the rules again nulls the rule of every marker on the board, so the whole board is checked, which names
    // each marker's rule again
    if( isRulesEdit )
    {
        try
        {
            m_drcEngine->InitEngine( m_editFrame->GetBoard()->GetDesignRulesPath() );
            m_isOnlineEngineStale = false;
        }
        catch( PARSE_ERROR& )
        {
            // The worker reads the same file, and its result says so
        }

        scope.AddWholeBoard();
    }

    if( !m_onlineWorker )
    {
        // The copy is made from the board as it is now, this commit included: only the run is asked for
        startOnlineWorker();
        m_onlineWorker->RequestRun( scope );
    }
    else
    {
        submitVisibilityIfChanged();
        m_onlineWorker->SetUnits( userUnits() );

        // Every commit goes over, with an empty scope when nothing on-line can change, so the copy stays the board
        const long long                          captureStart = monotonicNanoseconds();
        std::unique_ptr<DRC_CHECK_BOARD_CHANGES> changes =
                DRC_CHECK_BOARD_CHANGES::Capture( *m_editFrame->GetBoard(), aAdded, aRemoved, aChanged );
        const long long captureEnd = monotonicNanoseconds();
        const uint64_t  generation = m_onlineWorker->SubmitChanges( std::move( changes ), scope );

        wxLogTrace( traceOnlineDrc,
                    wxS( "online-submit %lld generation %llu items %d scope %d whole %d capture %.1f ms" ), captureEnd,
                    static_cast<unsigned long long>( generation ),
                    static_cast<int>( aAdded.size() + aRemoved.size() + aChanged.size() ),
                    static_cast<int>( scope.GetIds().size() ), scope.IsWholeBoard() ? 1 : 0,
                    ( captureEnd - captureStart ) / 1e6 );
    }

    armOnlinePoll();
}


void DRC_TOOL::NoteOnlineSettingsChanged( bool aIsWholeBoard )
{
    if( !IsOnlineEnabled() )
    {
        retireOnlineWorker();
        m_isOnlineWorkerWanted = false;
        return;
    }

    DRC_ONLINE_PENDING scope;

    if( aIsWholeBoard )
        scope.AddWholeBoard();

    if( !m_onlineWorker )
    {
        startOnlineWorker();
        m_onlineWorker->RequestRun( scope );
    }
    else
    {
        BOARD* board = m_editFrame->GetBoard();

        m_onlineVisibleLayers = board->GetVisibleLayers();
        m_onlineVisibleElements = board->GetVisibleElements();
        m_onlineWorker->SetUnits( userUnits() );
        m_onlineWorker->SubmitSettings( DRC_CHECK_BOARD_SETTINGS::Capture( *board, board->GetDesignRulesPath() ),
                                        scope );
    }

    m_areOnlineSettingsStale = false;
    armOnlinePoll();
}


void DRC_TOOL::ResyncOnline( bool aIsWholeBoard )
{
    retireOnlineWorker();
    m_isOnlineWorkerWanted = false;
    m_areOnlineSettingsStale = false;

    if( !IsOnlineEnabled() )
        return;

    DRC_ONLINE_PENDING scope;

    if( aIsWholeBoard )
        scope.AddWholeBoard();

    startOnlineWorker();
    m_onlineWorker->RequestRun( scope );
    armOnlinePoll();
}


void DRC_TOOL::startOnlineWorker()
{
    BOARD* board = m_editFrame->GetBoard();

    retireOnlineWorker();

    // The editor's engine resolves the rules of what the worker finds, so it reads the rules of this board first
    if( m_isOnlineEngineStale && m_drcEngine )
    {
        try
        {
            m_drcEngine->InitEngine( board->GetDesignRulesPath() );
            m_isOnlineEngineStale = false;
        }
        catch( PARSE_ERROR& )
        {
        }
    }

    DRC_ONLINE_WORKER::OPTIONS options;
    options.m_units = userUnits();

    // The copy is captured here and built on the worker's thread, which takes a while on a large board and cannot be
    // cancelled: nothing waits for it, the first run simply starts once it is built
    m_onlineWorker = DRC_ONLINE_WORKER::Start( *board, board->GetDesignRulesPath(), options );
    m_onlineVisibleLayers = board->GetVisibleLayers();
    m_onlineVisibleElements = board->GetVisibleElements();
    m_isOnlineWorkerWanted = false;
    m_areOnlineSettingsStale = false;
    m_wasOnlineSettled = true;
}


void DRC_TOOL::retireOnlineWorker()
{
    if( !m_onlineWorker )
        return;

    // Its results are about a copy that is no longer kept: they are dropped with it
    m_onlineWorker->RequestStop();
    m_retiredWorkers.push_back( std::move( m_onlineWorker ) );

    DRC_ONLINE_WORKER_STATE settled;
    settled.m_isSettled = true;
    updateOnlineBox( settled );

    armOnlinePoll();
}


void DRC_TOOL::reapRetiredWorkers( bool aIsWaiting )
{
    std::erase_if( m_retiredWorkers,
                   [&]( const std::unique_ptr<DRC_ONLINE_WORKER>& aWorker )
                   {
                       return aIsWaiting || aWorker->HasEnded();
                   } );
}


void DRC_TOOL::submitVisibilityIfChanged()
{
    BOARD* board = m_editFrame->GetBoard();

    if( !m_onlineWorker
        || ( board->GetVisibleLayers() == m_onlineVisibleLayers
             && board->GetVisibleElements() == m_onlineVisibleElements ) )
    {
        return;
    }

    // No on-line kind reads what is visible, so nothing is checked for it; the copy just stays equal to the board
    m_onlineVisibleLayers = board->GetVisibleLayers();
    m_onlineVisibleElements = board->GetVisibleElements();
    m_onlineWorker->SubmitSettings( DRC_CHECK_BOARD_SETTINGS::Capture( *board, board->GetDesignRulesPath() ),
                                    DRC_ONLINE_PENDING() );
}


void DRC_TOOL::armOnlinePoll()
{
    if( !m_onlinePollTimer )
    {
        m_onlinePollTimer = std::make_unique<ONLINE_TIMER>(
                [this]()
                {
                    PollOnline();
                } );
    }

    if( !m_onlinePollTimer->IsRunning() )
        m_onlinePollTimer->Start( ONLINE_POLL_MILLISECONDS, wxTIMER_CONTINUOUS );
}


void DRC_TOOL::CancelOnlineRun()
{
    if( m_onlineWorker )
        m_onlineWorker->Cancel();
}


bool DRC_TOOL::canPublishOnline() const
{
    ZONE_FILLER_TOOL* zoneFiller = m_toolMgr->GetTool<ZONE_FILLER_TOOL>();
    wxEventLoopBase*  activeLoop = wxEventLoopBase::GetActive();

    // Only from the main loop at rest: a timer also fires inside a modal dialog, a menu, a progress box or a tool's
    // wxYield(), whose callers hold items, commits and tool state that the marker commit would change under them
    const bool isNestedLoop =
            !activeLoop || ( wxTheApp && activeLoop != wxTheApp->GetMainLoop() ) || activeLoop->IsYielding();

    if( isNestedLoop || m_drcRunning || ( zoneFiller && zoneFiller->IsBusy() ) )
        return false;

    // Nor while something is being dragged: the markers wait for the button to come up
    wxMouseState mouse = wxGetMouseState();

    return !mouse.LeftIsDown() && !mouse.RightIsDown() && !mouse.MiddleIsDown();
}


void DRC_TOOL::PollOnline()
{
    // A dialog that publishing shows (an error) runs a loop of its own, in which this timer fires again
    if( m_isOnlinePolling || !m_editFrame )
        return;

    m_isOnlinePolling = true;

    std::exception_ptr error;

    reapRetiredWorkers( false );

    if( !IsOnlineEnabled() )
    {
        retireOnlineWorker();
        m_isOnlineWorkerWanted = false;
    }

    const bool canPublish = canPublishOnline();

    if( canPublish && m_isOnlineWorkerWanted && !m_onlineWorker )
        startOnlineWorker();

    if( canPublish && m_areOnlineSettingsStale && m_onlineWorker )
        NoteOnlineSettingsChanged( false );

    if( m_onlineWorker )
    {
        if( canPublish )
        {
            while( std::unique_ptr<DRC_ONLINE_WORKER_RESULT> result = m_onlineWorker->TakeResult() )
            {
                // Reported once the result is on the board and the box is put right
                if( result->m_error && !error )
                    error = result->m_error;

                publishOnlineResult( *result );
            }
        }

        updateOnlineBox( m_onlineWorker->GetState() );
    }

    const bool isIdle =
            ( !m_onlineWorker
              || ( m_onlineWorker->GetState().m_isSettled && m_onlineWorker->GetState().m_resultsWaiting == 0 ) )
            && m_retiredWorkers.empty() && !m_isOnlineWorkerWanted && !m_areOnlineSettingsStale;

    if( isIdle && m_onlinePollTimer )
        m_onlinePollTimer->Stop();

    m_isOnlinePolling = false;

    if( error )
        Pgm().HandleException( error );
}


void DRC_TOOL::publishOnlineResult( DRC_ONLINE_WORKER_RESULT& aResult )
{
    const bool isIncomplete = aResult.m_isIncomplete;
    const bool isError = aResult.m_error != nullptr;
    const bool wasRun = aResult.m_wasRun;

    wxLogTrace( traceOnlineDrc, wxS( "online-result %lld generation %llu markers %d" ), monotonicNanoseconds(),
                static_cast<unsigned long long>( aResult.m_generation ), static_cast<int>( aResult.m_markers.size() ) );

    DRC_ONLINE_RESULT published = m_onlineWorker->Publish( *m_editFrame->GetBoard(), m_drcEngine.get(), aResult );

    // A run that stopped early publishes no marker (Prepare() sees to it): the board keeps the ones it had
    replaceOnlineMarkers( published );

    if( isError )
        m_onlineStatusAfterBox = _( "On-line DRC incomplete: stopped by an error" );
    else if( isIncomplete )
        m_onlineStatusAfterBox = _( "On-line DRC incomplete: canceled" );
    else
        m_onlineStatusAfterBox = wxEmptyString;

    // Said at once for a run that stopped early; a finished run clears the Checking line when the box goes
    if( isError || isIncomplete || m_isOnlineBoxShown )
    {
        m_editFrame->SetStatusText( m_onlineStatusAfterBox );
        m_onlineStatusShown = m_onlineStatusAfterBox;
    }

    wxLogTrace( traceOnlineDrc, wxS( "online-publish %lld generation %llu run %d incomplete %d error %d whole %d" ),
                monotonicNanoseconds(), static_cast<unsigned long long>( aResult.m_generation ), wasRun ? 1 : 0,
                isIncomplete ? 1 : 0, isError ? 1 : 0, aResult.m_scope.IsWholeBoard() ? 1 : 0 );
    traceOnlineMarkers( wxS( "online" ) );

    m_editFrame->GetCanvas()->RequestRefresh();
}


void DRC_TOOL::updateOnlineBox( const DRC_ONLINE_WORKER_STATE& aState )
{
    PCB_DRC_RUN_BOX* box = m_editFrame ? m_editFrame->GetDrcRunBox() : nullptr;
    const auto       now = std::chrono::steady_clock::now();

    if( m_wasOnlineSettled && !aState.m_isSettled )
        m_onlineBusySince = now;

    if( m_wasOnlineSettled != aState.m_isSettled )
    {
        wxLogTrace( traceOnlineDrc, wxS( "online-worker %s %lld" ),
                    aState.m_isSettled ? wxS( "settled" ) : wxS( "busy" ), monotonicNanoseconds() );
    }

    m_wasOnlineSettled = aState.m_isSettled;

    if( !box || !m_editFrame->GetCanvas() )
        return;

    KIGFX::VIEW* view = m_editFrame->GetCanvas()->GetView();

    // The box stays up from the first run that lasts until the worker has settled, superseded runs and all
    const bool isShown =
            !aState.m_isSettled
            && ( m_isOnlineBoxShown
                 || ( aState.m_isRunning
                      && now - m_onlineBusySince >= std::chrono::milliseconds( ONLINE_BOX_MILLISECONDS ) ) );

    if( !isShown )
    {
        if( m_isOnlineBoxShown )
        {
            m_isOnlineBoxShown = false;

            if( box->SetShown( false ) )
                view->Update( box, KIGFX::REPAINT );

            if( m_onlineCancelFilter )
            {
                wxEvtHandler::RemoveFilter( m_onlineCancelFilter.get() );
                m_onlineCancelFilter.reset();
            }

            m_editFrame->SetStatusText( m_onlineStatusAfterBox );
            m_onlineStatusShown = m_onlineStatusAfterBox;
            m_onlineBoxState = DRC_RUN_BOX_STATE();
            m_editFrame->GetCanvas()->RequestRefresh();

            wxLogTrace( traceOnlineDrc, wxS( "online-box hidden %lld" ), monotonicNanoseconds() );
        }

        return;
    }

    if( !m_isOnlineBoxShown )
    {
        m_isOnlineBoxShown = true;
        m_onlineStatusAfterBox = wxEmptyString;

        // Cancel and Escape are looked for only while there is a box to cancel
        m_onlineCancelFilter = std::make_unique<ONLINE_CANCEL_FILTER>( *this );
        wxEvtHandler::AddFilter( m_onlineCancelFilter.get() );

        wxLogTrace( traceOnlineDrc, wxS( "online-box shown %lld" ), monotonicNanoseconds() );
    }

    bool isChanged = box->SetShown( true );

    auto* settings = static_cast<KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );
    isChanged |= box->SetBackground( settings->GetBackgroundColor() );

    // Between two runs (one superseded, the next not started yet) the box keeps what it said.  The bar moves in steps
    // of a hundredth, and at most every ONLINE_BOX_REPAINT_MILLISECONDS unless the words change: each repaint redraws
    // the canvas's overlay, which the pointer is waiting on too.
    if( aState.m_isRunning )
    {
        DRC_RUN_BOX_STATE state;
        state.violations = aState.m_violations;
        state.checking = aState.m_phase;
        state.fraction = std::floor( aState.m_fraction * 100.0 ) / 100.0;

        const bool isWordsChanged =
                state.checking != m_onlineBoxState.checking || state.violations != m_onlineBoxState.violations;
        const bool isDue = now - m_onlineLastBoxRepaint >= std::chrono::milliseconds( ONLINE_BOX_REPAINT_MILLISECONDS );

        if( isChanged || isWordsChanged || ( isDue && state.fraction != m_onlineBoxState.fraction ) )
        {
            m_onlineBoxState = state;
            isChanged |= box->SetState( state );
        }

        const wxString checkingLine = BuildDrcCheckingLine( m_onlineBoxState.checking );

        if( checkingLine != m_onlineStatusShown )
        {
            m_onlineStatusShown = checkingLine;
            m_editFrame->SetStatusText( checkingLine );
        }
    }

    // Painted by the canvas when it is next idle, like any other change: input that is waiting comes first
    if( isChanged )
    {
        m_onlineLastBoxRepaint = now;
        view->Update( box, KIGFX::REPAINT );
        m_editFrame->GetCanvas()->RequestRefresh();
    }
}


void DRC_TOOL::traceOnlineMarkers( const wxString& aWhat ) const
{
    if( !wxLog::IsAllowedTraceMask( traceOnlineDrc ) )
        return;

    BOARD*                  board = m_editFrame->GetBoard();
    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( board->GetDesignSettings() );
    std::vector<wxString>   lines;

    for( PCB_MARKER* marker : board->Markers() )
    {
        std::shared_ptr<RC_ITEM> item = marker->GetRCItem();

        if( marker->GetMarkerType() != MARKER_BASE::MARKER_DRC || !codes.contains( item->GetErrorCode() ) )
            continue;

        std::vector<wxString> ids;

        for( const KIID& id : item->GetIDs() )
        {
            if( id != niluuid )
                ids.push_back( id.AsString() );
        }

        std::sort( ids.begin(), ids.end() );

        wxString line = wxString::Format( wxS( "%d %d %d %d" ), item->GetErrorCode(), marker->GetPos().x,
                                          marker->GetPos().y, static_cast<int>( marker->GetLayer() ) );

        for( const wxString& id : ids )
            line << wxS( " " ) << id;

        line << wxS( " " ) << item->GetErrorMessage( false );
        lines.push_back( line );
    }

    std::sort( lines.begin(), lines.end() );

    wxLogTrace( traceOnlineDrc, wxS( "%s-markers %lld count %d" ), aWhat, monotonicNanoseconds(),
                static_cast<int>( lines.size() ) );

    for( const wxString& line : lines )
        wxLogTrace( traceOnlineDrc, wxS( "%s-marker %s" ), aWhat, line );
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

    // The markers go before the check puts new ones on the board: until then the exclusions are not recorded from them
    DRC_EXCLUSIONS_HOLD exclusionsHold( *board );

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

    bool     isCancelled = false;
    wxString failure;

    {
        WX_PROGRESS_REPORTER reporter( m_editFrame, _( "Running Design Rule Check" ),
                                       static_cast<int>( m_drcEngine->GetTestProviders().size() ) + 2, PR_CAN_ABORT );

        m_drcEngine->SetViolationLimit( aOptions.m_violationLimit );

        failure = RunTests( &reporter, aOptions.m_refillZones, aOptions.m_reportAllTrackErrors, aOptions.m_testParity );

        m_drcEngine->SetViolationLimit( std::nullopt );
        isCancelled = reporter.IsCancelled();
    }

    // A report of a run that failed would read as a board with less wrong with it than it has
    if( aOptions.m_createReportFile && failure.empty() )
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

    traceOnlineMarkers( wxS( "batch" ) );

    m_editFrame->GetCanvas()->Refresh();

    // Not opened after a failure: an empty panel would read as no violations
    if( failure.empty() )
    {
        m_editFrame->ShowMessagesPanel();
    }
    else
    {
        m_editFrame->SetStatusText( _( "Design rule check failed: results are incomplete" ) );
        DisplayErrorMessage( m_editFrame, _( "Design rule check failed. Its results are incomplete." ), failure );
    }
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
    else if( aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_TYPE_MISMATCH || aDRCItem->GetErrorCode() == DRCE_FOOTPRINT )
    {
        return _( "Edit Footprint Properties..." );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_PADSTACK || aDRCItem->GetErrorCode() == DRCE_PADSTACK_INVALID )
    {
        return _( "Edit Pad Properties..." );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_TEXT_HEIGHT || aDRCItem->GetErrorCode() == DRCE_LINE_WIDTH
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
    else if( aDRCItem->GetErrorCode() == DRCE_DANGLING_TRACK || aDRCItem->GetErrorCode() == DRCE_DANGLING_VIA )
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
    else if( aDRCItem->GetErrorCode() == DRCE_FOOTPRINT_TYPE_MISMATCH || aDRCItem->GetErrorCode() == DRCE_FOOTPRINT
             || aDRCItem->GetErrorCode() == DRCE_PADSTACK || aDRCItem->GetErrorCode() == DRCE_PADSTACK_INVALID
             || aDRCItem->GetErrorCode() == DRCE_TEXT_HEIGHT || aDRCItem->GetErrorCode() == DRCE_LINE_WIDTH
             || aDRCItem->GetErrorCode() == DRCE_MIRRORED_TEXT_ON_FRONT_LAYER
             || aDRCItem->GetErrorCode() == DRCE_UNMIRRORED_TEXT_ON_BACK_LAYER )

    {
        BOARD_ITEM* item = m_pcb->ResolveItem( aDRCItem->GetMainItemID() );

        m_editFrame->OnEditItemRequest( item );
    }
    else if( aDRCItem->GetErrorCode() == DRCE_DANGLING_TRACK || aDRCItem->GetErrorCode() == DRCE_DANGLING_VIA )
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
    Go( &DRC_TOOL::PrevMarker, ACTIONS::prevMarker.MakeEvent() );
    Go( &DRC_TOOL::NextMarker, ACTIONS::nextMarker.MakeEvent() );
    Go( &DRC_TOOL::ExcludeMarker, ACTIONS::excludeMarker.MakeEvent() );
    Go( &DRC_TOOL::RemoveExclusion, PCB_ACTIONS::removeExclusion.MakeEvent() );
    Go( &DRC_TOOL::CrossProbe, EVENTS::PointSelectedEvent );
    Go( &DRC_TOOL::CrossProbe, EVENTS::SelectedEvent );
}

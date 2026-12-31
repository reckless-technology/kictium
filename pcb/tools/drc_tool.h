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

#ifndef DRC_TOOL_H
#define DRC_TOOL_H

#include <board_commit.h>
#include <kiid.h>
#include <board.h>
#include <pcb_marker.h>
#include <geometry/seg.h>
#include <geometry/shape_poly_set.h>
#include <chrono>
#include <memory>
#include <vector>
#include <tools/pcb_tool_base.h>
#include <drc/drc_online_check.h>
#include <drc/drc_online_worker.h>
#include <widgets/pcb_heads_up_model.h>
#include <layer_ids.h>
#include <lset.h>


#define DRC_TOOL_NAME "pcb.DRCTool"


class PCB_EDIT_FRAME;
class DIALOG_DRC;
class DRC_ITEM;
class WX_PROGRESS_REPORTER;
class DRC_ENGINE;
class DIALOG_DESIGN_RULE_CHECK;
struct DRC_BATCH_OPTIONS;
class wxTimer;


class DRC_TOOL : public PCB_TOOL_BASE
{
public:
    DRC_TOOL();
    ~DRC_TOOL();

    /// @copydoc TOOL_INTERACTIVE::Reset()
    void Reset( RESET_REASON aReason ) override;

    /**
     * Opens the DRC dialog.  The dialog is only created if it is not already in existence.
     *
     * @param aParent is the parent window for modal invocations.  If nullptr, the parent will
     * be the PCB_EDIT_FRAME and the dialog will be modeless.
     */
    void ShowDRCDialog( wxWindow* aParent );

    int ShowDRCDialog( const TOOL_EVENT& aEvent );

    /// T D: the Design Rule Checker dialog, which runs the batch check when it is asked to
    int ShowCheckerDialog( const TOOL_EVENT& aEvent );

    /// C C: the batch check with the saved settings, and no dialog
    int CompileDRC( const TOOL_EVENT& aEvent );

    /// T M: delete the violations from the board; waived ones stay
    int ResetErrorMarkers( const TOOL_EVENT& aEvent );

    /// Shift+V: show the Messages panel on the violations
    int BrowseViolations( const TOOL_EVENT& aEvent );

    /**
     * Run the batch check as \a aOptions say, in place of the markers the board has: the markers it finds go to the
     * board, which fills the Messages panel and the overlay, and the Messages panel is shown when it is done.
     */
    void RunBatch( const DRC_BATCH_OPTIONS& aOptions );

    /**
     * Note a committed edit, from the board's change notification.  With on-line DRC on, what the commit changed is
     * copied and handed to the on-line worker at once, which checks it on its own thread; a run in flight is superseded
     * by it.  An edit to a keepout area, or a footprint with one, has the engine's rules made again
     * (DRC_ENGINE::IsImplicitRuleSource()), and with the switch on the whole board is then checked.
     */
    void NoteBoardEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                        const std::vector<BOARD_ITEM*>& aChanged );

    /// Check the whole board on-line (the rules were changed), once the engine has been given the rules again
    void RequestOnlineWholeBoard() { NoteOnlineSettingsChanged( true ); }

    /**
     * Hand the on-line worker what a check reads besides the items, after it changed: the rules, board setup, the
     * on-line flags and severities, net classes, visibility.  The editor's engine must already have read the rules.
     *
     * @param aIsWholeBoard runs a check of the whole board, for a change that can change any violation
     */
    void NoteOnlineSettingsChanged( bool aIsWholeBoard );

    /**
     * Copy the whole board for the on-line worker again, after a change that is not a commit and reaches the items:
     * nets renamed, a netlist update.
     *
     * @param aIsWholeBoard runs a check of the whole board
     */
    void ResyncOnline( bool aIsWholeBoard );

    /// True while the Preferences switch "On-line DRC" is on
    bool IsOnlineEnabled() const;

    /// True while the on-line worker has anything queued, being applied or running
    bool IsOnlineRunning() const;

    /// Take what the on-line worker has finished and bring the box up to date now, rather than at the next tick
    void PollOnline();

    /// Cancel the on-line run in flight, if any; the markers it had found are kept, and so are the ones it had not
    /// reached
    void CancelOnlineRun();

    DIALOG_DRC* GetDRCDialog() { return m_drcDialog; }

    /**
     * Check to see if the DRC_TOOL dialog is currently shown
     */
    bool IsDRCDialogShown();

    /**
     * Check to see if the DRC engine is running the tests
     */
    bool IsDRCRunning() const { return m_drcRunning; }

    /**
     * Close and free the DRC dialog.
     */
    void DestroyDRCDialog();

    std::shared_ptr<DRC_ENGINE> GetDRCEngine() { return m_drcEngine; }

    /**
     * Run the DRC tests.
     *
     * @return empty, or what made the run fail: its results are then incomplete and the caller says so.
     */
    [[nodiscard]] wxString RunTests( PROGRESS_REPORTER* aProgressReporter, bool aRefillZones,
                                     bool aReportAllTrackErrors, bool aTestFootprints );

    int PrevMarker( const TOOL_EVENT& aEvent );
    int NextMarker( const TOOL_EVENT& aEvent );
    int CrossProbe( const TOOL_EVENT& aEvent );

    /**
     * A more "active" CrossProbe which will open the DRC dialog if it is closed.  Used when
     * double-clicking on a marker.
     */
    void CrossProbe( const PCB_MARKER* aMarker );

    /// Exclude the selected markers that are not excluded yet
    int ExcludeMarker( const TOOL_EVENT& aEvent );

    /// Make the selected excluded markers violations again
    int RemoveExclusion( const TOOL_EVENT& aEvent );

    /// The DRC markers of \a aSelection that are excluded, or those that are not
    static std::vector<PCB_MARKER*> SelectedMarkers( const SELECTION& aSelection, bool aIsExcluded );

    /**
     * The violations the right-click menu lists for the objects of \a aSelection, each once: first those the board
     * shows, then the excluded ones, so that an exclusion can be removed.  Empty while DRC errors are hidden.
     */
    static std::vector<PCB_MARKER*> ViolationsOf( const BOARD& aBoard, const SELECTION& aSelection );

    /**
     * Exclude markers of \a aBoard, or make them violations again, in the design settings too.  A marker already in
     * the state asked for is left alone, so an exclusion keeps its comment.
     *
     * @return the markers that changed
     */
    static std::vector<PCB_MARKER*> ChangeExclusions( BOARD& aBoard, const std::vector<PCB_MARKER*>& aMarkers,
                                                      bool aIsExcluded );

    /// #ChangeExclusions on the editor's board, with the canvas and the Messages panel following.  Not an undo step.
    void SetViolationsExcluded( const std::vector<PCB_MARKER*>& aMarkers, bool aIsExcluded );

    wxString FixDRCErrorMenuText( const std::shared_ptr<RC_ITEM>& aDRCItem );
    void     FixDRCError( const std::shared_ptr<RC_ITEM>& aDRCItem );

private:
    /// Set up handlers for various events.
    void setTransitions() override;

    /**
     * Update needed pointers from the one pointer which is known not to change.
     */
    void updatePointers( bool aDRCWasCancelled );

    EDA_UNITS userUnits() const { return m_editFrame->GetUserUnits(); }

    /// Delete the board's DRC markers (and the waived ones too when \a aIncludeExclusions), view and all
    void deleteMarkers( bool aIncludeExclusions );

    /// Start the on-line worker on a copy of the board as it is now
    void startOnlineWorker();

    /// Stop the on-line worker without waiting for it: it is destroyed once its thread has ended
    void retireOnlineWorker();

    /// Destroy the retired workers whose threads have ended, or every one when \a aIsWaiting
    void reapRetiredWorkers( bool aIsWaiting );

    /// Hand the worker the board's settings, if the visible layers or items have changed since it last had them
    void submitVisibilityIfChanged();

    /// Keep the pull timer running, 100 ms apart, until the worker has settled and everything is published
    void armOnlinePoll();

    /// True when nothing holds the board: the main loop at rest, no button down, no batch run or fill
    bool canPublishOnline() const;

    /// Put what the worker found on the board: decisions 46 and 47, then the board, the view and the lists
    void publishOnlineResult( DRC_ONLINE_WORKER_RESULT& aResult );

    /// Show, update or hide the box and the status bar's Checking line from the worker's state
    void updateOnlineBox( const DRC_ONLINE_WORKER_STATE& aState );

    /// Replace the stale markers with the new ones on the board, the view, the overlay and Messages
    void replaceOnlineMarkers( DRC_ONLINE_RESULT& aResult );

    /// Note on the trace the on-line markers on the board, as \a aWhat ("online" or "batch") has left them
    void traceOnlineMarkers( const wxString& aWhat ) const;

    class ONLINE_CANCEL_FILTER;

    /// Go to the next (\a aStep 1) or previous (-1) violation: show and select it
    void stepMarker( int aStep );

private:
    PCB_EDIT_FRAME*             m_editFrame;
    BOARD*                      m_pcb;
    DIALOG_DRC*                 m_drcDialog;
    bool                        m_drcRunning;
    std::shared_ptr<DRC_ENGINE> m_drcEngine;
    KIID                        m_lastMarkerId; ///< The violation Next and Previous Marker went to last

    std::unique_ptr<DRC_ONLINE_WORKER>              m_onlineWorker;
    std::vector<std::unique_ptr<DRC_ONLINE_WORKER>> m_retiredWorkers; ///< stopping, not yet ended
    std::unique_ptr<wxTimer>                        m_onlinePollTimer;
    std::unique_ptr<ONLINE_CANCEL_FILTER>           m_onlineCancelFilter; ///< installed while the box is shown

    bool              m_isOnlineWorkerWanted = false;   ///< a new board: the worker starts at the next tick
    bool              m_areOnlineSettingsStale = false; ///< the model was reloaded: the settings go at the next tick
    bool              m_isOnlineEngineStale = true;     ///< the rules are read again before the worker starts
    bool              m_isOnlineBoxShown = false;
    bool              m_isOnlinePolling = false; ///< PollOnline() is on the stack
    bool              m_wasOnlineSettled = true;
    LSET              m_onlineVisibleLayers; ///< what the worker's copy has
    GAL_SET           m_onlineVisibleElements;
    wxString          m_onlineStatusAfterBox; ///< what the status bar says once the box goes
    wxString          m_onlineStatusShown;    ///< what the on-line check last put in the status bar
    DRC_RUN_BOX_STATE m_onlineBoxState;       ///< what the box says now
    std::chrono::steady_clock::time_point m_onlineLastBoxRepaint;
    std::chrono::steady_clock::time_point m_onlineBusySince;
};


#endif // DRC_TOOL_H

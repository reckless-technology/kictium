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
#include <atomic>
#include <chrono>
#include <memory>
#include <vector>
#include <tools/pcb_tool_base.h>
#include <drc/drc_online_check.h>


#define DRC_TOOL_NAME "pcbnew.DRCTool"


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
     * Note a committed edit, from the board's change notification.  With on-line DRC on, the items of the edit are
     * checked a moment later, once no other edit follows; a run in flight is superseded by it.  With the switch off
     * only one thing is kept: an edit to a keepout area, or a footprint with one, has the engine's rules made again
     * before the next run (DRC_ENGINE::IsImplicitRuleSource()).
     */
    void NoteBoardEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                        const std::vector<BOARD_ITEM*>& aChanged );

    /// Check the whole board on-line (the rules were changed), once the engine has been given the rules again
    void RequestOnlineWholeBoard();

    /// True while the Preferences switch "On-line DRC" is on
    bool IsOnlineEnabled() const;

    /// True while an on-line run is in flight
    bool IsOnlineRunning() const { return m_isOnlineRunning; }

    /// Run what is pending now, without the wait for further edits: for the editor's idle moments and for tests
    void RunOnlinePending();

    /// Cancel the on-line run in flight, if any; the markers found so far stay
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
     */
    void RunTests( PROGRESS_REPORTER* aProgressReporter, bool aRefillZones,
                   bool aReportAllTrackErrors, bool aTestFootprints );

    int PrevMarker( const TOOL_EVENT& aEvent );
    int NextMarker( const TOOL_EVENT& aEvent );
    int CrossProbe( const TOOL_EVENT& aEvent );

    /**
     * A more "active" CrossProbe which will open the DRC dialog if it is closed.  Used when
     * double-clicking on a marker.
     */
    void CrossProbe( const PCB_MARKER* aMarker );

    int ExcludeMarker( const TOOL_EVENT& aEvent );

    wxString FixDRCErrorMenuText( const std::shared_ptr<RC_ITEM>& aDRCItem );
    void FixDRCError( const std::shared_ptr<RC_ITEM>& aDRCItem );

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

    /// Wait the debounce time and then run what is pending
    void armOnlineTimer();

    /// The run itself, on the interface thread; returns whether anything was checked
    bool runOnline();

    /// Called from the run's progress: show the box after 250 ms, look for a Cancel, let the screen repaint
    void pumpOnlineRun( DRC_ONLINE_PROGRESS& aProgress );

    /// Replace the stale markers with the new ones on the board, the view, the overlay and Messages
    void replaceOnlineMarkers( DRC_ONLINE_RESULT& aResult );

    /// The on-line run in flight, from its start to its end on every way out: the tool holds the run's progress, and
    /// keeps the batch run and the next on-line run out, exactly as long as the progress lives
    class ONLINE_RUN_GUARD
    {
    public:
        ONLINE_RUN_GUARD( DRC_TOOL& aTool, DRC_ONLINE_PROGRESS& aProgress );
        ~ONLINE_RUN_GUARD();

        ONLINE_RUN_GUARD( const ONLINE_RUN_GUARD& ) = delete;
        ONLINE_RUN_GUARD& operator=( const ONLINE_RUN_GUARD& ) = delete;

    private:
        DRC_TOOL& m_tool;
    };

    /// Go to the next (\a aStep 1) or previous (-1) violation: show and select it
    void stepMarker( int aStep );

private:
    PCB_EDIT_FRAME*             m_editFrame;
    BOARD*                      m_pcb;
    DIALOG_DRC*                 m_drcDialog;
    bool                        m_drcRunning;
    std::shared_ptr<DRC_ENGINE> m_drcEngine;
    KIID                        m_lastMarkerId; ///< The violation Next and Previous Marker went to last

    std::unique_ptr<wxTimer> m_onlineTimer;
    DRC_ONLINE_PENDING       m_onlinePending;
    DRC_ONLINE_PROGRESS*     m_onlineProgress = nullptr; ///< The run in flight (ONLINE_RUN_GUARD), for a new edit
    bool                     m_isOnlineRunning = false;
    bool                     m_isOnlineSuperseded = false;
    bool                     m_isOnlineEngineStale = true; ///< The rules are read again before the next run
    bool                     m_isOnlineBoxShown = false;
    std::atomic<int>         m_onlineViolations = 0;
    std::chrono::steady_clock::time_point m_onlineRunStart;
    std::chrono::steady_clock::time_point m_onlineLastPump;
    std::chrono::steady_clock::time_point m_onlineLastRepaint;
};


#endif  // DRC_TOOL_H

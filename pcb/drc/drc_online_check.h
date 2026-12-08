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

#ifndef DRC_ONLINE_CHECK_H
#define DRC_ONLINE_CHECK_H

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <wx/string.h>

#include <eda_units.h>
#include <kiid.h>
#include <progress_reporter.h>

class BOARD;
class BOARD_ITEM;
class BOARD_DESIGN_SETTINGS;
class DRC_ENGINE;
class DRC_ITEM;
class PCB_MARKER;


/**
 * What edits have happened since the last on-line check ran.
 *
 * It holds ids and never item pointers: the notification of a commit hands over pointers, but the check runs a moment
 * later, and by then an item may have been deleted by a later commit or an undo.  An id that no longer names an item
 * has nothing to check, and its markers are found by the ids their violations carry.
 */
class DRC_ONLINE_PENDING
{
public:
    /**
     * Note the items of one committed edit.  Markers and items that no on-line kind can have a violation about (text
     * and drawings off the copper layers, groups, dimensions) are not noted.
     *
     * @return true if anything was noted.
     */
    bool AddEdit( const std::vector<BOARD_ITEM*>& aAdded, const std::vector<BOARD_ITEM*>& aRemoved,
                  const std::vector<BOARD_ITEM*>& aChanged );

    /// Note that the whole board is to be checked (a rule changed)
    void AddWholeBoard() { m_isWholeBoard = true; }

    bool IsEmpty() const { return !m_isWholeBoard && m_ids.empty(); }

    bool IsWholeBoard() const { return m_isWholeBoard; }

    /// The ids of the items to check, footprints' children included, and of the items an edit removed
    const std::unordered_set<KIID>& GetIds() const { return m_ids; }

    /// The ids of the items the edits named themselves, which are what a scope is made of
    const std::unordered_set<KIID>& GetRootIds() const { return m_rootIds; }

    /// Take everything \a aOther holds, for a run that was superseded and has to be done again with the new edits
    void Merge( const DRC_ONLINE_PENDING& aOther );

    void Clear();

    /// True when an edit of \a aItem can change what an on-line check says
    static bool IsRelevant( const BOARD_ITEM* aItem );

private:
    bool                     m_isWholeBoard = false;
    std::unordered_set<KIID> m_ids;
    std::unordered_set<KIID> m_rootIds;
};


/**
 * The progress of one on-line run, readable and cancellable from any thread.
 *
 * The providers report from their worker threads and the interface thread asks whether to go on, so everything here
 * is guarded.  RequestCancel() is what Cancel, a new commit and a superseding run call; the engine's providers stop at
 * their next report.
 *
 * The refresh handler runs in the middle of a provider, while the provider's worker tasks are still running and hold
 * its locals.  Nothing it throws may unwind the provider past those tasks, so KeepRefreshing() catches it, keeps it for
 * GetError() and cancels the run instead: the provider then stops the ordinary way, waiting for its tasks.
 */
class DRC_ONLINE_PROGRESS : public PROGRESS_REPORTER
{
public:
    DRC_ONLINE_PROGRESS() = default;

    /// Called on the interface thread from KeepRefreshing(), so the owner can repaint and look for a cancel
    void SetRefreshHandler( std::function<void()> aHandler ) { m_refreshHandler = std::move( aHandler ); }

    void RequestCancel() { m_isCancelled = true; }

    /// What the refresh handler threw, which cancelled the run; null if it threw nothing
    std::exception_ptr GetError() const { return m_error; }

    /// The phase the run is in now: the Checking line
    wxString GetPhaseText() const;

    /// How far along the run is, from 0 to 1
    double GetFraction() const;

    // PROGRESS_REPORTER
    void SetNumPhases( int aNumPhases ) override;
    void AddPhases( int aNumPhases ) override;
    void BeginPhase( int aPhase ) override;
    void AdvancePhase() override;
    void AdvancePhase( const wxString& aMessage ) override;
    void Report( const wxString& aMessage ) override;
    void SetCurrentProgress( double aProgress ) override;
    void SetMaxProgress( int aMaxProgress ) override;
    void AdvanceProgress() override;
    bool KeepRefreshing( bool aWait = false ) override;
    void SetTitle( const wxString& ) override {}
    bool IsCancelled() const override { return m_isCancelled; }

private:
    mutable std::mutex    m_mutex;
    wxString              m_phaseText;
    int                   m_numPhases = 1;
    int                   m_phase = 0;
    int                   m_maxProgress = 0;
    int                   m_progressCount = 0;
    double                m_currentProgress = 0.0;
    std::atomic<bool>     m_isCancelled = false;
    std::function<void()> m_refreshHandler;
    std::exception_ptr    m_error; ///< Written and read on the interface thread only
};


/**
 * What an on-line run found and what it replaces.
 *
 * It holds no pointer into the board: the markers it replaces are named by their ids, and are looked for on the board
 * when they are replaced, so a marker something else has deleted since is simply not there.  The markers it found are
 * its own until the caller hands them to the board.
 */
struct DRC_ONLINE_RESULT
{
    /// False when nothing was run: no kind is on-line, or nothing of the board was in the scope
    bool m_wasRun = false;

    /// Cancelled, superseded or stopped by an error: the run's markers are the caller's to keep or drop (the worker's
    /// Prepare() drops them), and the status bar says so
    bool m_isIncomplete = false;

    /// The ids of the scope's markers from before; the caller removes and frees those still on the board
    std::vector<KIID> m_staleMarkerIds;

    /// The markers the run found, not yet on the board; the caller moves them to it
    std::vector<std::unique_ptr<PCB_MARKER>> m_newMarkers;

    /// How many violations the run has found, for the box (also set while it runs, by the handler)
    int m_violationCount = 0;

    /// What stopped the run, if it was stopped by an exception rather than finished or cancelled; null otherwise
    std::exception_ptr m_error;
};


/**
 * The on-line design rule check: the batch's providers, run on the items of an edit.
 *
 * The run is the engine's scoped run (DRC_ENGINE::RunScopedTests), limited to the violation codes of the kinds whose
 * Online flag is set.  It replaces the markers of the scope's items and leaves every other marker alone: a marker is
 * the scope's when one of the items its violation names is.  Waived markers stay waived: a violation found again that
 * was waived before is made a waived marker, as after a batch run.
 *
 * Nothing here knows a window.  Collect() finds, and the caller replaces on the board with the view and the lists the
 * editor keeps in step (ApplyToBoard() is the plain replacement, for a board with no editor).
 */
class DRC_ONLINE_CHECK
{
public:
    /// The violation codes of the kinds whose Online flag is set in \a aSettings, none if no kind is
    static std::unordered_set<int> OnlineCodes( const BOARD_DESIGN_SETTINGS& aSettings );

    /**
     * Run the providers of \a aCodes on what \a aPending names.  \a aEngine must have been initialized for the board.
     * \a aOnViolation, when given, is told the count after each violation found.
     *
     * Nothing escapes: an exception from the engine's run or from \a aProgress's refresh handler ends the run as
     * incomplete, with the exception in the result.  On every way out the engine is left with no progress reporter and
     * no violation handler: the ones this sets refer to \a aProgress and to this call's own locals.
     */
    static DRC_ONLINE_RESULT Collect( BOARD* aBoard, DRC_ENGINE& aEngine, EDA_UNITS aUnits,
                                      const DRC_ONLINE_PENDING& aPending, const std::unordered_set<int>& aCodes,
                                      DRC_ONLINE_PROGRESS& aProgress, const std::function<void( int )>& aOnViolation );

    /// The markers of \a aIds still on \a aBoard
    static std::vector<PCB_MARKER*> MarkersStillOnBoard( const BOARD* aBoard, const std::vector<KIID>& aIds );

    /// Delete the stale markers and add the new ones to \a aBoard, which has no view to tell
    static void ApplyToBoard( BOARD* aBoard, DRC_ONLINE_RESULT& aResult );
};

#endif // DRC_ONLINE_CHECK_H

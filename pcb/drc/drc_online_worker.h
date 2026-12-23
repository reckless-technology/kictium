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

#ifndef DRC_ONLINE_WORKER_H
#define DRC_ONLINE_WORKER_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <wx/filename.h>
#include <wx/string.h>

#include <thread_pool.h>

#include <drc/drc_constraint_types.h>
#include <drc/drc_online_check.h>
#include <eda_units.h>
#include <kiid.h>
#include <layer_ids.h>
#include <lset.h>

class BOARD;
class DRC_CHECK_BOARD;
class DRC_CHECK_BOARD_CHANGES;
class DRC_CHECK_BOARD_SETTINGS;
class DRC_ENGINE;
class DRC_RULE;
class PCB_MARKER;


/**
 * Which rule of an engine decided a violation, recorded so that the same rule can be found in another engine built
 * from the same settings: the worker's engine and the editor's read the same rules into the same order, but each
 * holds its own DRC_RULE objects, and the worker's are freed whenever it reads its rules again.
 *
 * A rule is named by what it was made from (its source, name, net class, layers, condition and the item an implicit
 * rule was made for) and, since a rules file may hold several rules alike in all of that, by how many rules alike
 * come before it.
 */
struct DRC_ONLINE_RULE_KEY
{
    bool                m_hasRule = false;
    DRC_IMPLICIT_SOURCE m_source{};
    wxString            m_name;
    wxString            m_netclass;
    wxString            m_layerSource;
    LSET                m_layers;
    wxString            m_condition;
    KIID                m_implicitItemId = niluuid;
    int                 m_ordinal = 0;

    /// True when \a aRule was made from what this key names, whatever its place
    bool Describes( const DRC_RULE& aRule ) const;

    /// The key of every rule of \a aEngine, for looking up the rules of one run
    static std::unordered_map<const DRC_RULE*, DRC_ONLINE_RULE_KEY> KeysOf( const DRC_ENGINE& aEngine );

    /// The rule of \a aEngine this key names, or null when it has none
    DRC_RULE* Find( const DRC_ENGINE& aEngine ) const;
};


/**
 * What one run of the worker found, handed to the interface thread.
 *
 * It holds no pointer into either board or either engine.  The markers are the run's own and are on no board; their
 * violations name items by id, their rule pointers and provider pointers are null, and the rule that decided each is
 * in m_ruleKeys, at the same place, to be resolved in the editor's engine when the result is published.
 */
struct DRC_ONLINE_WORKER_RESULT
{
    /// The generation the check board had reached when the run started: the last change set or settings set applied
    uint64_t m_generation = 0;

    /// What the run checked
    DRC_ONLINE_PENDING m_scope;

    /// The violation codes the run reported, those of the kinds whose Online flag is set in the check board
    std::unordered_set<int> m_codes;

    /// False when nothing was run: no kind is on-line, or the check board could not be made or its rules read
    bool m_wasRun = false;

    /// Cancelled by the person, or stopped by an error: Prepare() drops what the run found, and the markers on the
    /// board stay as they were
    bool m_isIncomplete = false;

    /// What stopped the run, or what went wrong applying a change before it; null if nothing did
    std::exception_ptr m_error;

    std::vector<std::unique_ptr<PCB_MARKER>> m_markers;
    std::vector<DRC_ONLINE_RULE_KEY>         m_ruleKeys;

    DRC_ONLINE_WORKER_RESULT();
    ~DRC_ONLINE_WORKER_RESULT();
    DRC_ONLINE_WORKER_RESULT( DRC_ONLINE_WORKER_RESULT&& ) noexcept;
    DRC_ONLINE_WORKER_RESULT& operator=( DRC_ONLINE_WORKER_RESULT&& ) noexcept;
};


/**
 * Which items the interface has edited, and in which generation: what a result older than an edit may no longer say
 * anything about (decision 46).  It lives on the interface thread.
 */
class DRC_ONLINE_EDITS
{
public:
    /// Note that the change set or settings set of generation \a aGeneration edited \a aIds
    void NoteEdit( const std::unordered_set<KIID>& aIds, uint64_t aGeneration );

    /// Note that generation \a aGeneration may have changed what is said about every item (a settings set whose scope
    /// is the whole board)
    void NoteWholeBoardEdit( uint64_t aGeneration );

    /// True when an edit after generation \a aGeneration touched \a aId
    bool IsEditedSince( const KIID& aId, uint64_t aGeneration ) const;

    /// True when an edit after generation \a aGeneration touched every item
    bool IsWholeBoardEditedSince( uint64_t aGeneration ) const { return m_wholeBoardGeneration > aGeneration; }

    /// Forget what no later result can ask about: results come in order, so after one of generation \a aGeneration
    /// is published no result older than it will be
    void ForgetUpTo( uint64_t aGeneration );

    size_t Size() const { return m_lastEdit.size(); }

private:
    std::unordered_map<KIID, uint64_t> m_lastEdit;
    uint64_t                           m_wholeBoardGeneration = 0;
};


/**
 * Where a worker's run is, for the box and the Checking line: read by the interface thread at its own pace.
 */
struct DRC_ONLINE_WORKER_STATE
{
    bool     m_isRunning = false; ///< a run is in flight
    bool     m_isSettled = false; ///< nothing is queued, being applied or running
    wxString m_phase;             ///< the Checking line of the run in flight
    double   m_fraction = 0.0;    ///< how far the run in flight is, from 0 to 1
    int      m_violations = 0;    ///< violations found by the run in flight so far
    uint64_t m_appliedGeneration = 0;
    size_t   m_resultsWaiting = 0;
    int      m_runsStarted = 0;
    int      m_runsSuperseded = 0;
};


/**
 * On-line design rule checks on a thread of their own (decisions 41 and 45).
 *
 * The worker is one dedicated std::thread, never a task of the shared pool: a run waits on the pool's tasks, and a pool
 * task that waits on pool tasks deadlocks a pool of one thread.  The thread owns a private copy of the board (the
 * check board) and that copy's engine: it builds them, runs on them and frees them, and nothing else touches them.
 *
 * The interface thread hands over, never shares.  Its inbox takes change sets (what a commit changed, copied), settings
 * sets (everything but the items, copied), and the scope each of them adds; each is owned by the worker once handed
 * over.  Its outbox holds results, which name items by id.  A change set or settings set that arrives while a run is
 * in flight cancels that run: the worker lets it drain, applies everything queued, merges the scopes, and runs again,
 * so a superseded run's scope is not lost.  Cancel() is the person's cancel: the run in flight stops, and what it found
 * is a result marked incomplete.
 *
 * The worker never calls the interface: the interface pulls (GetState(), TakeResult()) on its own timer, so nothing is
 * ever posted to a window that may be gone.  The destructor cancels the run in flight and joins the thread, which is
 * the only time the interface thread waits for the worker.
 *
 * Every public member is for the interface thread, the one thread that owns the board the worker copies.  A result is
 * put on the board with Publish() (decisions 46 and 47).
 *
 * The worker's engine has no drawing sheet.  The only check that reads one, unresolved variables in the title block,
 * is in a provider that has no item scope and so never runs on-line, and a drawing sheet built here would read the
 * process-wide drawing sheet model from the worker's thread.
 */
class DRC_ONLINE_WORKER
{
public:
    struct OPTIONS
    {
        EDA_UNITS          m_units = EDA_UNITS::MM;
        std::optional<int> m_violationLimit; ///< as DRC_ENGINE::SetViolationLimit(); the engine's default when none

        /// The priority of the run pool's threads: the lowest, so on-line DRC yields to everything else on the
        /// machine.  Only the tests ask for another, so a busy machine does not starve them (#1043).
        BS::os_thread_priority m_poolPriority = BS::os_thread_priority::lowest;
    };

    /**
     * Start the thread, which builds the check board from what was captured of the board (DRC_CHECK_BOARD_SETTINGS
     * and DRC_CHECK_BOARD_CHANGES::CaptureAll()).  The copy is generation 0; nothing is checked until a scope is
     * submitted.
     */
    DRC_ONLINE_WORKER( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings,
                       std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aItems, const OPTIONS& aOptions );

    /// Capture \a aBoard on the calling thread and start a worker on its copy
    static std::unique_ptr<DRC_ONLINE_WORKER> Start( BOARD& aBoard, const wxFileName& aRulesPath,
                                                     const OPTIONS& aOptions );

    /// Cancel the run in flight and join the thread; whatever is still queued is dropped
    ~DRC_ONLINE_WORKER();

    /**
     * Ask the thread to end, without waiting for it: the run in flight is cancelled and nothing queued is applied.
     * The thread still frees the check board, which takes a while on a large board, and a check board being built is
     * finished first.  Once HasEnded() says so, destroying the worker no longer waits.
     */
    void RequestStop();

    /// True once the thread has ended, after RequestStop() or the destructor
    bool HasEnded() const { return m_hasEnded; }

    DRC_ONLINE_WORKER( const DRC_ONLINE_WORKER& ) = delete;
    DRC_ONLINE_WORKER& operator=( const DRC_ONLINE_WORKER& ) = delete;

    /**
     * Hand over what a commit changed (DRC_CHECK_BOARD_CHANGES::Capture()) and what it gives the next run to check.
     * The change set must come from the whole commit: a board listener now hears the teardrops a commit updates too.
     *
     * @param aScope is what the edit gives the next run to check (DRC_ONLINE_PENDING::AddEdit()), and also what a
     *               result computed before this change set may no longer speak for; empty when nothing on-line can
     *               change (the change is still applied, so that the copy stays equal to the board)
     * @return the generation of the change set
     */
    uint64_t SubmitChanges( std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aChanges, const DRC_ONLINE_PENDING& aScope );

    /**
     * Hand over everything but the items, after anything a check reads outside the items has changed: rules, board
     * setup, net classes, visibility, nets renamed or added by a netlist update.
     *
     * @param aScope is what the change gives the next run to check: the whole board after a change of rules, nothing
     *               after a change no on-line kind reads.  A whole-board scope also means that no result computed
     *               before the change speaks for anything.
     * @return the generation of the settings set
     */
    uint64_t SubmitSettings( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings, const DRC_ONLINE_PENDING& aScope );

    /// Ask for a run of \a aScope with no change to the copy
    void RequestRun( const DRC_ONLINE_PENDING& aScope );

    /// Set the units of the messages of the runs that start from now on
    void SetUnits( EDA_UNITS aUnits );

    /// The person's cancel: the run in flight stops and what it found is a result marked incomplete
    void Cancel();

    DRC_ONLINE_WORKER_STATE GetState() const;

    /// The oldest result not yet taken, or null; results come in the order of their runs
    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> TakeResult();

    /**
     * Turn a result into the markers to remove from \a aBoard and the markers to add to it, as
     * DRC_ONLINE_CHECK::Collect() does for a run on the board itself (DRC_TOOL::replaceOnlineMarkers() or
     * DRC_ONLINE_CHECK::ApplyToBoard() then puts it on the board), then forget the edits no later result can ask
     * about.
     *
     * - A result speaks only for ids that no edit has touched since its generation (decision 46): a marker naming one
     *   is left out of both the markers to remove and the markers to add, for the run of that later edit, already
     *   queued, speaks for it.  After a settings set whose scope was the whole board, an older result says nothing.
     * - A result marked incomplete, cancelled or stopped by an error, replaces and adds nothing: the board keeps the
     *   markers it had (#492).
     * - A new marker naming an id no longer on \a aBoard is dropped.
     * - A waived marker found again is waived again, with the same comment.
     * - Each new marker's rule is the rule of \a aEngine its key names, or null, and its provider is null, so a marker
     *   on the board points only into the editor's own engine (decision 47).
     *
     * @param aEngine is the editor's engine, initialized for \a aBoard; null resolves every rule to null
     */
    DRC_ONLINE_RESULT Publish( const BOARD& aBoard, const DRC_ENGINE* aEngine, DRC_ONLINE_WORKER_RESULT& aResult );

    /// Publish() with the edits given rather than the worker's own: what a result is turned into, on its own
    static DRC_ONLINE_RESULT Prepare( const BOARD& aBoard, const DRC_ENGINE* aEngine, DRC_ONLINE_WORKER_RESULT& aResult,
                                      const DRC_ONLINE_EDITS& aEdits );

    /// The edits noted so far, for tests
    const DRC_ONLINE_EDITS& GetEdits() const { return m_edits; }

    /**
     * Wait until nothing is queued, being applied or running, or until \a aTimeout passes.  For tests and for a batch
     * run that must not overlap: the interface otherwise never waits for the worker.
     *
     * @return true if the worker settled
     */
    bool WaitUntilSettled( std::chrono::milliseconds aTimeout ) const;

    /// The priority each of the run pool's threads read back once it had set its own (none where it could not be
    /// read), for tests.  Each thread adds its own when it starts.
    std::vector<std::optional<BS::os_thread_priority>> GetPoolThreadPriorities() const;

private:
    struct INBOX_ENTRY
    {
        uint64_t                                  m_generation = 0; ///< 0 for a scope alone
        std::unique_ptr<DRC_CHECK_BOARD_CHANGES>  m_changes;
        std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> m_settings;
        DRC_ONLINE_PENDING                        m_scope;
    };

    void submit( INBOX_ENTRY&& aEntry );
    void threadMain();

    /// Run on the check board; the worker thread only
    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> runOnce( DRC_CHECK_BOARD& aCheck, const DRC_ONLINE_PENDING& aScope,
                                                       uint64_t aGeneration, EDA_UNITS aUnits,
                                                       std::shared_ptr<DRC_ONLINE_PROGRESS> aProgress );

    // Handed to the thread when it starts, and its own from then on
    std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> m_initialSettings;
    std::unique_ptr<DRC_CHECK_BOARD_CHANGES>  m_initialItems;
    std::optional<int>                        m_violationLimit;
    BS::os_thread_priority                    m_poolPriority;

    // Shared by the two threads, guarded by m_mutex
    mutable std::mutex                                    m_mutex;
    std::condition_variable                               m_wake;    ///< the worker waits on it for its inbox
    mutable std::condition_variable                       m_settled; ///< WaitUntilSettled() waits on it
    std::deque<INBOX_ENTRY>                               m_inbox;
    std::deque<std::unique_ptr<DRC_ONLINE_WORKER_RESULT>> m_outbox;
    std::shared_ptr<DRC_ONLINE_PROGRESS>                  m_progress;       ///< the run in flight, or null
    std::atomic<int>                                      m_violations = 0; ///< found by the run in flight
    EDA_UNITS                                             m_units;
    uint64_t                                              m_appliedGeneration = 0;
    bool                                                  m_isBusy = true; ///< building, applying or running
    bool                                                  m_isStopping = false;
    bool                                                  m_isCancelledByPerson = false;
    int                                                   m_runsStarted = 0;
    int                                                   m_runsSuperseded = 0;
    std::vector<std::optional<BS::os_thread_priority>>    m_poolThreadPriorities;

    // The interface thread's own
    uint64_t         m_submittedGeneration = 0;
    DRC_ONLINE_EDITS m_edits;

    std::atomic<bool> m_hasEnded = false;

    std::thread m_thread; ///< last: started when everything above exists
};

#endif // DRC_ONLINE_WORKER_H

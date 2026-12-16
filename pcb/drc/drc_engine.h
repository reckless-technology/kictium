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

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <math/box2.h>
#include <mutex>
#include <shared_mutex>
#include <vector>
#include <unordered_map>
#include <unordered_set>

#include <kiid.h>
#include <layer_ids.h>
#include <units_provider.h>
#include <lset.h>
#include <drc/drc_rule.h>
#include <thread_pool.h>


/**
 * Cache key for own clearance lookups, combining item UUID and layer.
 */
struct DRC_OWN_CLEARANCE_CACHE_KEY
{
    KIID         m_uuid;
    PCB_LAYER_ID m_layer;

    bool operator==( const DRC_OWN_CLEARANCE_CACHE_KEY& aOther ) const
    {
        return m_uuid == aOther.m_uuid && m_layer == aOther.m_layer;
    }
};


namespace std
{
template <>
struct hash<DRC_OWN_CLEARANCE_CACHE_KEY>
{
    std::size_t operator()( const DRC_OWN_CLEARANCE_CACHE_KEY& aKey ) const
    {
        std::size_t seed = 0xa82de1c0;
        seed ^= std::hash<KIID>{}( aKey.m_uuid ) + 0x9e3779b9 + ( seed << 6 ) + ( seed >> 2 );
        seed ^= std::hash<int>{}( static_cast<int>( aKey.m_layer ) ) + 0x9e3779b9 + ( seed << 6 ) + ( seed >> 2 );
        return seed;
    }
};
} // namespace std


class BOARD_COMMIT;
class BOARD_DESIGN_SETTINGS;
class DRC_TEST_PROVIDER;
class DRC_TEST_PROVIDER_CREEPAGE;
class PCB_EDIT_FRAME;
class DS_PROXY_VIEW_ITEM;
class BOARD_ITEM;
class BOARD;
class PCB_MARKER;
class NETCLASS;
class NETLIST;
class NETINFO_ITEM;
class ZONE;
class PROGRESS_REPORTER;
class REPORTER;
class wxFileName;

namespace KIGFX
{
class VIEW_OVERLAY;
};

void drcPrintDebugMessage( int level, const wxString& msg, const char* function, int line );

#define drc_dbg( level, fmt, ... )                                                                                     \
    drcPrintDebugMessage( level, wxString::Format( fmt, __VA_ARGS__ ), __FUNCTION__, __LINE__ );

class DRC_RULE_CONDITION;
class DRC_ITEM;
class DRC_RULE;
class DRC_CONSTRAINT;


typedef std::function<void( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos, int aLayer,
                            const std::function<void( PCB_MARKER* )>& aPathGenerator )>
        DRC_VIOLATION_HANDLER;


/**
 * The items a scoped DRC run checks, for on-line DRC: the items an edit added or changed.
 *
 * A footprint brings its pads, drawings, fields and zones with it.  A scoped run reports only the
 * violations that involve an item of the scope, and it reports every one of them that a batch run
 * of the same board reports.
 */
class DRC_ITEM_SCOPE
{
public:
    explicit DRC_ITEM_SCOPE( const std::vector<BOARD_ITEM*>& aItems );

    /// The items of the scope, footprints' children included
    const std::vector<BOARD_ITEM*>& GetItems() const { return m_items; }

    bool Contains( const BOARD_ITEM* aItem ) const { return m_itemSet.contains( aItem ); }

    bool ContainsId( const KIID& aId ) const { return m_ids.contains( aId ); }

    /// The ids of the scope's items, footprints' children included
    const std::unordered_set<KIID>& GetIds() const { return m_ids; }

    /// True if any of the items the violation names is an item of the scope
    bool Involves( const DRC_ITEM& aViolation ) const;

    bool HasZones() const { return m_hasZones; }

private:
    std::vector<BOARD_ITEM*>              m_items;
    std::unordered_set<const BOARD_ITEM*> m_itemSet;
    std::unordered_set<KIID>              m_ids;
    bool                                  m_hasZones = false;
};


/**
 * Batch result for clearance-related constraints to reduce per-query overhead during PNS routing.
 */
struct DRC_CLEARANCE_BATCH
{
    int clearance = 0;
    int holeClearance = 0;
    int holeToHole = 0;
    int edgeClearance = 0;
    int physicalClearance = 0;
};


/**
 * Design Rule Checker object that performs all the DRC tests.
 *
 * Optionally reports violations via a DRC_VIOLATION_HANDLER, user-level progress via a
 * PROGRESS_REPORTER and rule parse errors via a REPORTER, all set through various setter
 * calls.
 *
 * Note that EvalRules() has yet another optional REPORTER for reporting resolution info to
 * the user.
 */
/**
 * The longest a run waits for its worker tasks before it reports progress again, and so reads a cancel.  The steps a
 * run takes on its own thread report as often (DRC_ENGINE::PulseProgress()).
 */
inline constexpr int DRC_PROGRESS_INTERVAL_MS = 25;


class DRC_ENGINE : public UNITS_PROVIDER
{
    // They need to change / restore the violation handler
    friend class DRC_TEST_PROVIDER_CREEPAGE;

public:
    DRC_ENGINE( BOARD* aBoard = nullptr, BOARD_DESIGN_SETTINGS* aSettings = nullptr );
    virtual ~DRC_ENGINE();

    // We own several lists of raw pointers.  Don't let the compiler fill in copy c'tors that
    // will only land us in trouble.
    DRC_ENGINE( const DRC_ENGINE& ) = delete;
    DRC_ENGINE& operator=( const DRC_ENGINE& ) = delete;

    void   SetBoard( BOARD* aBoard ) { m_board = aBoard; }
    BOARD* GetBoard() const { return m_board; }

    void                   SetDesignSettings( BOARD_DESIGN_SETTINGS* aSettings ) { m_designSettings = aSettings; }
    BOARD_DESIGN_SETTINGS* GetDesignSettings() const { return m_designSettings; }

    void     SetSchematicNetlist( NETLIST* aNetlist ) { m_schematicNetlist = aNetlist; }
    NETLIST* GetSchematicNetlist() const { return m_schematicNetlist; }

    void                SetDrawingSheet( DS_PROXY_VIEW_ITEM* aDrawingSheet ) { m_drawingSheet = aDrawingSheet; }
    DS_PROXY_VIEW_ITEM* GetDrawingSheet() const { return m_drawingSheet; }

    void SetDebugOverlay( std::shared_ptr<KIGFX::VIEW_OVERLAY> aOverlay ) { m_debugOverlay = aOverlay; }

    std::shared_ptr<KIGFX::VIEW_OVERLAY> GetDebugOverlay() const { return m_debugOverlay; }

    /**
     * Set an optional DRC violation handler (receives DRC_ITEMs and positions).
     */
    void SetViolationHandler( DRC_VIOLATION_HANDLER aHandler ) { m_violationHandler = std::move( aHandler ); }

    void ClearViolationHandler() { m_violationHandler = DRC_VIOLATION_HANDLER(); }

    /**
     * Set an optional reporter for user-level progress info.
     */
    void               SetProgressReporter( PROGRESS_REPORTER* aProgRep ) { m_progressReporter = aProgRep; }
    PROGRESS_REPORTER* GetProgressReporter() const { return m_progressReporter; }

    /**
     * Set the priority at which this engine's providers and cache generator submit tasks to the shared thread pool.
     *
     * A task at a higher priority than the queued ones of this engine is taken first, so an engine set to a low
     * priority (the on-line check uses BS::pr::low) does not hold up other users of the pool, such as the connectivity
     * work of the interface thread, which submit at the default 0. A task already running is not interrupted. Set it
     * before a run starts; it is not meant to change during one.
     *
     * @param aPriority is a value of BS::pr or any value of BS::priority_t (a signed 8-bit integer); the default is 0.
     */
    void        SetPoolPriority( std::int8_t aPriority ) { m_poolPriority = aPriority; }
    std::int8_t GetPoolPriority() const { return m_poolPriority; }

    /**
     * Give this engine a thread pool of its own for its providers' and cache generator's tasks, in place of the shared
     * one; null goes back to the shared pool.  The on-line worker gives its engine a pool of half the machine's
     * threads, so that a run never has every core and the interface thread and the renderer keep the rest.  The pool
     * must outlive every run of the engine.
     */
    void SetThreadPool( thread_pool* aPool ) { m_threadPool = aPool; }

    /// The pool this engine's tasks go to: its own, or the shared one
    thread_pool& GetThreadPool() const { return m_threadPool ? *m_threadPool : GetKiCadThreadPool(); }

    /*
     * Set an optional reporter for rule parse/compile/run-time errors and log-level progress
     * information.
     *
     * Note: if no log reporter is installed rule parse/compile/run-time errors are returned
     * via a thrown PARSE_ERROR exception.
     */
    void SetLogReporter( REPORTER* aReporter ) { m_logReporter = aReporter; }

    /**
     * Initialize the DRC engine.
     *
     * @throws PARSE_ERROR if the rules file contains errors
     */
    void InitEngine( const wxFileName& aRulePath );

    void InitEngine( const std::shared_ptr<DRC_RULE>& rule );

    /**
     * Whether the implicit rules are made from @a aItem: a keepout area, or a footprint with one.  Those rules keep a
     * pointer to their area, and a copy of its layers and what it disallows, so an engine must be initialized again
     * after an item like this is added, removed, replaced or changed, before it evaluates anything, and before a
     * removed or replaced one is freed.
     */
    static bool IsImplicitRuleSource( const BOARD_ITEM* aItem );

    /**
     * Run the DRC tests.
     */
    void RunTests( EDA_UNITS aUnits, bool aReportAllTrackErrors, bool aTestFootprints,
                   BOARD_COMMIT* aCommit = nullptr );

    /**
     * Run the providers that can take an item scope on @a aItems alone, for on-line DRC.
     *
     * Only violations that involve an item of the scope are reported, and every violation a batch
     * run (RunTests()) of the same board reports that involves one of them is reported: the same
     * providers run the same tests, so the two cannot disagree about what a violation is.
     * Providers that cannot take a scope do not run.
     *
     * Call it with the board as a commit leaves it; it regenerates the caches its providers read.
     */
    void RunScopedTests( EDA_UNITS aUnits, const std::vector<BOARD_ITEM*>& aItems, bool aReportAllTrackErrors );

    /**
     * As above, but only the violation codes of \a aOnlyCodes are tested and reported: the codes of the kinds whose
     * Online flag is set.  A provider whose codes are all left out finds its error limits spent and does no work.
     */
    void RunScopedTests( EDA_UNITS aUnits, const std::vector<BOARD_ITEM*>& aItems, bool aReportAllTrackErrors,
                         const std::unordered_set<int>& aOnlyCodes );

    /**
     * As RunScopedTests() with every item of the board in the scope, but as a run without a scope: the providers that
     * take a scope test everything, as in a batch run, and neither the list of items nor what reaches them is built.
     * The result is the same as a scoped run over all the items.  Only the violation codes of \a aOnlyCodes are tested
     * and reported.
     */
    void RunWholeBoardTests( EDA_UNITS aUnits, bool aReportAllTrackErrors, const std::unordered_set<int>& aOnlyCodes );

    /// The scope of the scoped run in progress, or nullptr outside one
    const DRC_ITEM_SCOPE* GetItemScope() const { return m_itemScope.get(); }

    bool IsErrorLimitExceeded( int error_code );

    /**
     * Set how many violations of each code a run reports before it stops reporting that code.
     *
     * Without a value (the default) the engine keeps its built-in limits: 199 for each code and 499 for
     * clearance and unconnected items. A value replaces all of them (a run still sets an ignored code to 0) and starts the
     * count again at once.
     */
    void SetViolationLimit( std::optional<int> aLimit );

    std::optional<int> GetViolationLimit() const { return m_violationLimit; }

    /**
     * Return the number of violations of \a error_code that may still be reported.
     *
     * Providers which collect candidates before reporting them can use this to bound the
     * collection instead of accumulating violations the report will discard.
     */
    int GetErrorLimit( int error_code );

    DRC_CONSTRAINT EvalRules( DRC_CONSTRAINT_T aConstraintType, const BOARD_ITEM* a, const BOARD_ITEM* b,
                              PCB_LAYER_ID aLayer, REPORTER* aReporter = nullptr );

    DRC_CONSTRAINT EvalZoneConnection( const BOARD_ITEM* a, const BOARD_ITEM* b, PCB_LAYER_ID aLayer,
                                       REPORTER* aReporter = nullptr );

    /**
     * Evaluate all clearance-related constraints in a single batch call.
     * This reduces per-call overhead during interactive PNS routing.
     *
     * @param a First board item
     * @param b Second board item (may be nullptr)
     * @param aLayer Layer to evaluate constraints on
     * @return DRC_CLEARANCE_BATCH containing all clearance constraint values
     */
    DRC_CLEARANCE_BATCH EvalClearanceBatch( const BOARD_ITEM* a, const BOARD_ITEM* b, PCB_LAYER_ID aLayer );

    /**
     * Get the cached own clearance for an item on a specific layer.
     *
     * This is used by BOARD_CONNECTED_ITEM::GetOwnClearance() to avoid re-evaluating
     * DRC rules on every paint refresh.
     *
     * @param aItem the item to get clearance for.
     * @param aLayer the layer in question.
     * @param aSource optionally reports the source as a user-readable string.
     * @return the clearance in internal units.
     */
    int GetCachedOwnClearance( const BOARD_ITEM* aItem, PCB_LAYER_ID aLayer, wxString* aSource = nullptr );

    /**
     * Invalidate the clearance cache for a specific item.
     *
     * Called when item properties that could affect clearance (net, type, layer) change.
     *
     * @param aUuid the UUID of the item to invalidate.
     */
    void InvalidateClearanceCache( const KIID& aUuid );

    /**
     * Clear the entire clearance cache.
     *
     * Called when DRC rules change or board design settings change.
     */
    void ClearClearanceCache();

    /**
     * Initialize the clearance cache for all items on the board.
     *
     * Pre-populates the cache to avoid delays during first render. Should be called
     * after InitEngine() when a board is loaded.
     */
    void InitializeClearanceCache();

    void ProcessAssertions( const BOARD_ITEM* a, std::function<void( const DRC_CONSTRAINT* )> aFailureHandler,
                            REPORTER* aReporter = nullptr );

    bool HasRulesForConstraintType( DRC_CONSTRAINT_T constraintID );

    bool HasGeometryDependentRules() const { return m_hasGeometryDependentRules; }

    /**
     * True if the condition of a clearance rule, explicit or implicit, can read the geometry of an item: it calls a
     * geometry-dependent function or reads a measured property, such as a coordinate or a size. When false, the
     * clearance between two items does not depend on where they are or how large they are.
     */
    bool DoClearanceRulesReadGeometry() const { return m_doClearanceRulesReadGeometry; }

    /**
     * Where the conditions of the clearance rules can tell one place from another, as boxes in board coordinates.
     * Outside every box, each geometry-dependent function in those conditions gives the same answer wherever an item
     * lies, so two items that differ only in where they are, both clear of every box, get the same constraints.
     *
     * Only the area functions (intersectsArea(), insideArea(), intersectsKeepout() and enclosedByArea()) called with a
     * constant name or UUID can be bounded, by the areas that argument matches as the functions match it. A clearance
     * rule that reads a measured property, calls another geometry-dependent function, or passes "A", "B" or anything
     * but a constant gives no extent. The boxes are widened by twice the board's maximum error, and ignore layers.
     *
     * The extent is rebuilt when the rules are compiled again or the board's time stamp moves, which is also when the
     * board clears the area functions' caches. Not thread safe: for the router.
     *
     * @return the boxes, or no value when the rules can tell any two places apart
     */
    const std::optional<std::vector<BOX2I>>& ClearanceRuleExtent();

    bool GetReportAllTrackErrors() const { return m_reportAllTrackErrors; }
    bool GetTestFootprints() const { return m_testFootprints; }

    bool RulesValid() { return m_rulesValid; }

    /**
     * Rules the custom rules file holds that were left out of the ruleset because they cannot be honored, with
     * the reason and line on each. Valid after InitEngine().
     */
    const std::vector<std::shared_ptr<DRC_RULE>>& GetRejectedRules() const { return m_rejectedRules; }

    /// The rules in use, in the order InitEngine() made them
    const std::vector<std::shared_ptr<DRC_RULE>>& GetRules() const { return m_rules; }

    /**
     * Report a violation of the provider that is running.
     *
     * A provider's violations are held until it has finished and reported in a fixed order, so that a code which has
     * more violations than its limit keeps the same ones on every run.  \a aPathGenerator is therefore called after
     * this function has returned: it must not refer to anything local to the caller.
     */
    void ReportViolation( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos, int aMarkerLayer,
                          const std::function<void( PCB_MARKER* )>& aPathGenerator = {} );

    bool KeepRefreshing( bool aWait = false );
    void AdvanceProgress();
    void SetMaxProgress( int aSize );
    bool ReportProgress( double aProgress );

    /**
     * For a step that does not report on its own: report progress, so that a click or a cancel is seen, if
     * DRC_PROGRESS_INTERVAL_MS have passed since the last report, or at once with @a aForce.  Call it from the thread
     * that runs, never from a worker task; it is cheap enough to call for every item.
     *
     * @return false if the run was cancelled.
     */
    bool PulseProgress( bool aForce = false );

    bool ReportPhase( const wxString& aMessage );
    bool IsCancelled() const;

    REPORTER* GetLogReporter() const { return m_logReporter; }

    bool QueryWorstConstraint( DRC_CONSTRAINT_T aRuleId, DRC_CONSTRAINT& aConstraint, bool aUnconditionalOnly = false );
    bool HasConditionalConstraint( DRC_CONSTRAINT_T aConstraintId );
    bool HasUserDefinedConstraint( DRC_CONSTRAINT_T aConstraintId );
    bool HasUserDefinedPhysicalConstraint();
    std::set<int> QueryDistinctConstraints( DRC_CONSTRAINT_T aConstraintId );

    std::vector<DRC_TEST_PROVIDER*> GetTestProviders() const { return m_testProviders; };

    DRC_TEST_PROVIDER* GetTestProvider( const wxString& name ) const;

    /**
     * Evaluate a DRC condition against all board items and return matches.
     *
     * @param aExpression Expression to evaluate
     * @param aConstraint Constraint context for expression evaluation
     * @param aReporter Reporter for compile or evaluation errors
     */
    std::vector<BOARD_ITEM*> GetItemsMatchingCondition( const wxString&  aExpression,
                                                        DRC_CONSTRAINT_T aConstraint = ASSERTION_CONSTRAINT,
                                                        REPORTER*        aReporter = nullptr );

    std::vector<BOARD_ITEM*> GetItemsMatchingRule( const std::shared_ptr<DRC_RULE>& aRule,
                                                   REPORTER*                        aReporter = nullptr );

    static bool IsNetADiffPair( BOARD* aBoard, const NETINFO_ITEM* aNet, int& aNetP, int& aNetN );

    /**
     * Check if the given net is a diff pair, returning its polarity and complement if so
     * @param aNetName is the input net name, like DIFF_P
     * @param aComplementNet will be filled with the complement, like DIFF_N
     * @param aBaseDpName will be filled with the base name, like DIFF
     * @return 1 if aNetName is the positive half of a pair, -1 if negative, 0 if not a diff pair
     */
    static int MatchDpSuffix( const wxString& aNetName, wxString& aComplementNet, wxString& aBaseDpName );

    /**
     * Check if the given collision between a track and another item occurs during the track's
     * entry into a net-tie pad.
     */
    bool IsNetTieExclusion( int aTrackNetCode, PCB_LAYER_ID aTrackLayer, const VECTOR2I& aCollisionPos,
                            BOARD_ITEM* aCollidingItem );

private:
    /// Destroy this engine's provider instances, first clearing the pointers to them in its board's markers
    void resetOwnedProviders();

    /// Run one provider, holding its violations back and reporting them in a fixed order afterwards
    bool runProviderBuffered( DRC_TEST_PROVIDER* aProvider, EDA_UNITS aUnits );

    void flushPendingViolations();

    /// Hand a violation that is within its limit to the handler and the log
    void deliverViolation( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPos, int aMarkerLayer,
                           const std::function<void( PCB_MARKER* )>& aPathGenerator );

    void addRule( std::shared_ptr<DRC_RULE>& rule ) { m_rules.push_back( rule ); }

    /**
     * Load and parse a rule set from an sexpr text file.
     *
     * @throws PARSE_ERROR
     */
    void loadRules( const wxFileName& aPath );

    void compileRules();

    /**
     * Drop the compiled rules and everything computed from them, ahead of compiling a new set. Both InitEngine()
     * overloads start here, so no answer from one rule set outlives it.
     */
    void resetRules();

    struct DRC_ENGINE_CONSTRAINT
    {
        LSET                      layerTest;
        DRC_RULE_CONDITION*       condition;
        std::shared_ptr<DRC_RULE> parentRule;
        DRC_CONSTRAINT            constraint;

        // Pre-resolved zone pointer for implicit keepout disallow rules. Allows the fast
        // path in processConstraint to skip UUID parsing and expression evaluation by
        // doing a direct bounding box pre-filter against the keepout zone.
        ZONE* implicitKeepoutZone = nullptr;
    };

    void loadImplicitRules();

    /// Set each code's violation limit for a run, from the severities and the settable limit
    void resetErrorLimits();

    std::shared_ptr<DRC_RULE> createImplicitRule( const wxString& name, DRC_IMPLICIT_SOURCE aImplicitSource );

protected:
    BOARD_DESIGN_SETTINGS* m_designSettings;
    BOARD*                 m_board;
    DS_PROXY_VIEW_ITEM*    m_drawingSheet;
    NETLIST*               m_schematicNetlist;

    std::vector<std::shared_ptr<DRC_RULE>> m_rules;
    std::vector<std::shared_ptr<DRC_RULE>> m_rejectedRules;
    bool                                   m_rulesValid;
    /// This engine's own provider instances (never shared with another engine), and the way they are listed
    std::vector<std::unique_ptr<DRC_TEST_PROVIDER>> m_ownedProviders;
    bool                                            m_ownedAreShowMatches = false;
    std::vector<DRC_TEST_PROVIDER*>                 m_testProviders;

    std::optional<int> m_violationLimit;
    std::vector<int>   m_errorLimits;
    mutable std::mutex m_errorLimitsMutex;
    bool               m_reportAllTrackErrors;
    bool               m_testFootprints;

    /// Set for the length of a scoped run only
    std::unique_ptr<DRC_ITEM_SCOPE> m_itemScope;

    /// Set for the length of a scoped run that is limited to some violation codes only
    std::optional<std::unordered_set<int>> m_onlyCodes;

    // constraint -> rule -> provider
    std::map<DRC_CONSTRAINT_T, std::vector<DRC_ENGINE_CONSTRAINT*>*> m_constraintMap;

    DRC_VIOLATION_HANDLER m_violationHandler;

    /// A violation held back until its provider is done, with what it is ordered by
    struct PENDING_VIOLATION
    {
        std::shared_ptr<DRC_ITEM>          m_item;
        VECTOR2I                           m_pos;
        int                                m_markerLayer;
        std::function<void( PCB_MARKER* )> m_pathGenerator;
        wxString                           m_message;
        KIID                               m_mainItemId;
        KIID                               m_auxItemId;

        bool operator<( const PENDING_VIOLATION& aOther ) const;
    };

    /// Violations of a provider that is running, by error code, each a heap of the first ones in key order.
    /// Guarded by m_errorLimitsMutex, as is m_isBufferingViolations.
    std::map<int, std::vector<PENDING_VIOLATION>> m_pendingViolations;
    bool                                          m_isBufferingViolations = false;
    REPORTER*                                     m_logReporter;
    PROGRESS_REPORTER*                            m_progressReporter;
    std::int8_t                                   m_poolPriority = 0;     ///< The priority of this engine's pool tasks
    thread_pool*                                  m_threadPool = nullptr; ///< The engine's own pool, or null

    /// When PulseProgress() last reported, in the steady clock's milliseconds
    std::atomic<long long> m_lastPulseMilliseconds = 0;

    /// The providers of a run over a scope, or over the whole board when @a aItems is null, after its caches
    void runScopedProviders( EDA_UNITS aUnits, const std::vector<BOARD_ITEM*>* aItems );

    std::shared_ptr<KIGFX::VIEW_OVERLAY> m_debugOverlay;

    // Cache for GetOwnClearance lookups to improve rendering performance.
    // Key is (UUID, layer), value is clearance in internal units.
    // Protected by m_clearanceCacheMutex for thread-safe access during rendering.
    std::unordered_map<DRC_OWN_CLEARANCE_CACHE_KEY, int> m_ownClearanceCache;

    // Netclass name -> implicit netclass clearance rule for fast lookup in EvalRules.
    // Only written during InitEngine(), read during DRC and rendering.
    // Protected by m_clearanceCacheMutex for thread-safe access.
    std::unordered_map<wxString, DRC_RULE*> m_netclassClearances;

    // Mutex protecting clearance caches for thread-safe access.
    // Uses shared_mutex for reader-writer pattern (many concurrent reads, exclusive writes).
    mutable std::shared_mutex                                       m_clearanceCacheMutex;
    bool                                                            m_hasExplicitClearanceRules = false;
    bool                                                            m_hasGeometryDependentRules = false;
    bool                                                            m_hasDiffPairClearanceOverrides = false;
    std::map<DRC_CONSTRAINT_T, std::vector<DRC_ENGINE_CONSTRAINT*>> m_explicitConstraints;

    // Whether a clearance rule's condition can read an item's geometry; see DoClearanceRulesReadGeometry()
    bool m_doClearanceRulesReadGeometry = false;

    // See ClearanceRuleExtent(); valid while m_isClearanceRuleExtentValid and the board's time stamp is unchanged
    std::optional<std::vector<BOX2I>> computeClearanceRuleExtent() const;

    std::optional<std::vector<BOX2I>> m_clearanceRuleExtent;
    bool                              m_isClearanceRuleExtentValid = false;
    int                               m_clearanceRuleExtentTimeStamp = 0;
};

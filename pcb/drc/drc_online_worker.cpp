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

#include <drc/drc_online_worker.h>

#include <algorithm>
#include <map>
#include <utility>

#include <thread_pool.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_check_board.h>
#include <drc/drc_engine.h>
#include <drc/drc_exclusion.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <drc/drc_test_provider.h>
#include <pcb_marker.h>
#include <rc_item.h>


namespace
{

/// Everything a key names but the ordinal, as one string: rules alike in all of it are told apart by their place
wxString signatureOf( DRC_IMPLICIT_SOURCE aSource, const wxString& aName, const wxString& aNetclass,
                      const wxString& aLayerSource, const LSET& aLayers, const wxString& aCondition,
                      const KIID& aImplicitItemId )
{
    wxString signature;

    signature << static_cast<int>( aSource ) << wxS( '\x1f' ) << aName << wxS( '\x1f' ) << aNetclass << wxS( '\x1f' )
              << aLayerSource << wxS( '\x1f' ) << wxString( aLayers.FmtHex() ) << wxS( '\x1f' ) << aCondition
              << wxS( '\x1f' ) << aImplicitItemId.AsString();

    return signature;
}


wxString conditionOf( const DRC_RULE& aRule )
{
    return aRule.m_Condition ? aRule.m_Condition->GetExpression() : wxString();
}


wxString signatureOf( const DRC_RULE& aRule )
{
    return signatureOf( aRule.GetImplicitSource(), aRule.m_Name, aRule.m_ImplicitNetclass, aRule.m_LayerSource,
                        aRule.m_LayerCondition, conditionOf( aRule ), aRule.m_ImplicitItemId );
}


wxString signatureOf( const DRC_ONLINE_RULE_KEY& aKey )
{
    return signatureOf( aKey.m_source, aKey.m_name, aKey.m_netclass, aKey.m_layerSource, aKey.m_layers,
                        aKey.m_condition, aKey.m_implicitItemId );
}


/// The rules of an engine by signature, each list in the engine's order
std::map<wxString, std::vector<DRC_RULE*>> indexRules( const DRC_ENGINE& aEngine )
{
    std::map<wxString, std::vector<DRC_RULE*>> index;

    for( const std::shared_ptr<DRC_RULE>& rule : aEngine.GetRules() )
        index[signatureOf( *rule )].push_back( rule.get() );

    return index;
}


DRC_RULE* findIn( const std::map<wxString, std::vector<DRC_RULE*>>& aIndex, const DRC_ONLINE_RULE_KEY& aKey )
{
    if( !aKey.m_hasRule )
        return nullptr;

    auto it = aIndex.find( signatureOf( aKey ) );

    if( it == aIndex.end() || aKey.m_ordinal < 0 || static_cast<size_t>( aKey.m_ordinal ) >= it->second.size() )
        return nullptr;

    return it->second[aKey.m_ordinal];
}


bool isDrcMarker( const PCB_MARKER* aMarker )
{
    return aMarker->GetMarkerType() == MARKER_BASE::MARKER_DRC && aMarker->GetRCItem();
}

} // namespace


bool DRC_ONLINE_RULE_KEY::Describes( const DRC_RULE& aRule ) const
{
    return m_hasRule && signatureOf( aRule ) == signatureOf( *this );
}


std::unordered_map<const DRC_RULE*, DRC_ONLINE_RULE_KEY> DRC_ONLINE_RULE_KEY::KeysOf( const DRC_ENGINE& aEngine )
{
    std::unordered_map<const DRC_RULE*, DRC_ONLINE_RULE_KEY> keys;
    std::map<wxString, int>                                  seen;

    for( const std::shared_ptr<DRC_RULE>& rule : aEngine.GetRules() )
    {
        DRC_ONLINE_RULE_KEY key;

        key.m_hasRule = true;
        key.m_source = rule->GetImplicitSource();
        key.m_name = rule->m_Name;
        key.m_netclass = rule->m_ImplicitNetclass;
        key.m_layerSource = rule->m_LayerSource;
        key.m_layers = rule->m_LayerCondition;
        key.m_condition = conditionOf( *rule );
        key.m_implicitItemId = rule->m_ImplicitItemId;
        key.m_ordinal = seen[signatureOf( key )]++;

        keys[rule.get()] = std::move( key );
    }

    return keys;
}


DRC_RULE* DRC_ONLINE_RULE_KEY::Find( const DRC_ENGINE& aEngine ) const
{
    return findIn( indexRules( aEngine ), *this );
}


DRC_ONLINE_WORKER_RESULT::DRC_ONLINE_WORKER_RESULT() = default;
DRC_ONLINE_WORKER_RESULT::~DRC_ONLINE_WORKER_RESULT() = default;
DRC_ONLINE_WORKER_RESULT::DRC_ONLINE_WORKER_RESULT( DRC_ONLINE_WORKER_RESULT&& ) noexcept = default;
DRC_ONLINE_WORKER_RESULT& DRC_ONLINE_WORKER_RESULT::operator=( DRC_ONLINE_WORKER_RESULT&& ) noexcept = default;


void DRC_ONLINE_EDITS::NoteEdit( const std::unordered_set<KIID>& aIds, uint64_t aGeneration )
{
    for( const KIID& id : aIds )
    {
        uint64_t& last = m_lastEdit[id];
        last = std::max( last, aGeneration );
    }
}


void DRC_ONLINE_EDITS::NoteWholeBoardEdit( uint64_t aGeneration )
{
    m_wholeBoardGeneration = std::max( m_wholeBoardGeneration, aGeneration );
}


bool DRC_ONLINE_EDITS::IsEditedSince( const KIID& aId, uint64_t aGeneration ) const
{
    if( IsWholeBoardEditedSince( aGeneration ) )
        return true;

    auto it = m_lastEdit.find( aId );
    return it != m_lastEdit.end() && it->second > aGeneration;
}


void DRC_ONLINE_EDITS::ForgetUpTo( uint64_t aGeneration )
{
    std::erase_if( m_lastEdit,
                   [&]( const std::pair<const KIID, uint64_t>& aEntry )
                   {
                       return aEntry.second <= aGeneration;
                   } );
}


DRC_ONLINE_WORKER::DRC_ONLINE_WORKER( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings,
                                      std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aItems, const OPTIONS& aOptions ) :
        m_initialSettings( std::move( aSettings ) ),
        m_initialItems( std::move( aItems ) ),
        m_violationLimit( aOptions.m_violationLimit ),
        m_poolPriority( aOptions.m_poolPriority ),
        m_units( aOptions.m_units )
{
    m_thread = std::thread(
            [this]()
            {
                threadMain();
                m_hasEnded = true;
            } );
}


std::unique_ptr<DRC_ONLINE_WORKER> DRC_ONLINE_WORKER::Start( BOARD& aBoard, const wxFileName& aRulesPath,
                                                             const OPTIONS& aOptions )
{
    return std::make_unique<DRC_ONLINE_WORKER>( DRC_CHECK_BOARD_SETTINGS::Capture( aBoard, aRulesPath ),
                                                DRC_CHECK_BOARD_CHANGES::CaptureAll( aBoard ), aOptions );
}


std::vector<std::optional<BS::os_thread_priority>> DRC_ONLINE_WORKER::GetPoolThreadPriorities() const
{
    std::lock_guard<std::mutex> lock( m_mutex );
    return m_poolThreadPriorities;
}


DRC_ONLINE_WORKER::~DRC_ONLINE_WORKER()
{
    RequestStop();

    if( m_thread.joinable() )
        m_thread.join();

    // The thread has ended: what it left queued is this thread's to free
}


void DRC_ONLINE_WORKER::RequestStop()
{
    {
        std::lock_guard<std::mutex> lock( m_mutex );

        m_isStopping = true;

        if( m_progress )
            m_progress->RequestCancel();
    }

    m_wake.notify_all();
}


void DRC_ONLINE_WORKER::submit( INBOX_ENTRY&& aEntry )
{
    {
        std::lock_guard<std::mutex> lock( m_mutex );

        // A run in flight is about a copy that is about to change: stop it, and it is done again with this too
        if( aEntry.m_generation && m_progress )
            m_progress->RequestCancel();

        m_inbox.push_back( std::move( aEntry ) );
        m_isBusy = true;
    }

    m_wake.notify_all();
}


uint64_t DRC_ONLINE_WORKER::SubmitChanges( std::unique_ptr<DRC_CHECK_BOARD_CHANGES> aChanges,
                                           const DRC_ONLINE_PENDING&                aScope )
{
    INBOX_ENTRY entry;

    entry.m_generation = ++m_submittedGeneration;
    entry.m_changes = std::move( aChanges );
    entry.m_scope = aScope;

    m_edits.NoteEdit( aScope.GetIds(), entry.m_generation );

    if( aScope.IsWholeBoard() )
        m_edits.NoteWholeBoardEdit( entry.m_generation );

    uint64_t generation = entry.m_generation;
    submit( std::move( entry ) );
    return generation;
}


uint64_t DRC_ONLINE_WORKER::SubmitSettings( std::unique_ptr<DRC_CHECK_BOARD_SETTINGS> aSettings,
                                            const DRC_ONLINE_PENDING&                 aScope )
{
    INBOX_ENTRY entry;

    entry.m_generation = ++m_submittedGeneration;
    entry.m_settings = std::move( aSettings );
    entry.m_scope = aScope;

    m_edits.NoteEdit( aScope.GetIds(), entry.m_generation );

    if( aScope.IsWholeBoard() )
        m_edits.NoteWholeBoardEdit( entry.m_generation );

    uint64_t generation = entry.m_generation;
    submit( std::move( entry ) );
    return generation;
}


void DRC_ONLINE_WORKER::RequestRun( const DRC_ONLINE_PENDING& aScope )
{
    if( aScope.IsEmpty() )
        return;

    INBOX_ENTRY entry;
    entry.m_scope = aScope;

    // A scope alone changes nothing a run in flight reads, so that run finishes; this one follows it
    submit( std::move( entry ) );
}


void DRC_ONLINE_WORKER::SetUnits( EDA_UNITS aUnits )
{
    std::lock_guard<std::mutex> lock( m_mutex );
    m_units = aUnits;
}


void DRC_ONLINE_WORKER::Cancel()
{
    std::lock_guard<std::mutex> lock( m_mutex );

    if( m_progress )
    {
        m_isCancelledByPerson = true;
        m_progress->RequestCancel();
    }
}


DRC_ONLINE_WORKER_STATE DRC_ONLINE_WORKER::GetState() const
{
    DRC_ONLINE_WORKER_STATE              state;
    std::shared_ptr<DRC_ONLINE_PROGRESS> progress;

    {
        std::lock_guard<std::mutex> lock( m_mutex );

        progress = m_progress;
        state.m_isRunning = m_progress != nullptr;
        state.m_isSettled = !m_isBusy && m_inbox.empty();
        state.m_appliedGeneration = m_appliedGeneration;
        state.m_resultsWaiting = m_outbox.size();
        state.m_runsStarted = m_runsStarted;
        state.m_runsSuperseded = m_runsSuperseded;
    }

    // The progress has its own lock; it stays alive while it is held here, though the run may end meanwhile
    if( progress )
    {
        state.m_phase = progress->GetPhaseText();
        state.m_fraction = progress->GetFraction();
        state.m_violations = m_violations;
    }

    return state;
}


std::unique_ptr<DRC_ONLINE_WORKER_RESULT> DRC_ONLINE_WORKER::TakeResult()
{
    std::lock_guard<std::mutex> lock( m_mutex );

    if( m_outbox.empty() )
        return nullptr;

    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> result = std::move( m_outbox.front() );
    m_outbox.pop_front();
    return result;
}


bool DRC_ONLINE_WORKER::WaitUntilSettled( std::chrono::milliseconds aTimeout ) const
{
    std::unique_lock<std::mutex> lock( m_mutex );

    return m_settled.wait_for( lock, aTimeout,
                               [this]()
                               {
                                   return !m_isBusy && m_inbox.empty();
                               } );
}


DRC_ONLINE_RESULT DRC_ONLINE_WORKER::Publish( const BOARD& aBoard, const DRC_ENGINE* aEngine,
                                              DRC_ONLINE_WORKER_RESULT& aResult )
{
    DRC_ONLINE_RESULT published = Prepare( aBoard, aEngine, aResult, m_edits );

    // Every later result is at least this new, so it asks only about edits after this one
    m_edits.ForgetUpTo( aResult.m_generation );

    return published;
}


DRC_ONLINE_RESULT DRC_ONLINE_WORKER::Prepare( const BOARD& aBoard, const DRC_ENGINE* aEngine,
                                              DRC_ONLINE_WORKER_RESULT& aResult, const DRC_ONLINE_EDITS& aEdits )
{
    DRC_ONLINE_RESULT published;

    published.m_wasRun = aResult.m_wasRun;
    published.m_isIncomplete = aResult.m_isIncomplete;
    published.m_error = aResult.m_error;

    // A run that stopped early, cancelled or by an error, speaks for none of its scope: its markers are about only the
    // part it reached, under rules that may differ from those of the markers on the board.  Mixing the two shows
    // violations that no completed check produced (#492), so the board keeps the markers it had, unchanged, and the
    // status bar says the check is incomplete.
    //
    // After a change of settings that touched every item, the run of that change speaks for the whole board
    if( !aResult.m_wasRun || aResult.m_isIncomplete || aEdits.IsWholeBoardEditedSince( aResult.m_generation ) )
    {
        aResult.m_markers.clear();
        aResult.m_ruleKeys.clear();
        return published;
    }

    const uint64_t generation = aResult.m_generation;

    auto namesEditedItem = [&]( const RC_ITEM& aItem )
    {
        for( const KIID& id : aItem.GetIDs() )
        {
            if( id != niluuid && aEdits.IsEditedSince( id, generation ) )
                return true;
        }

        return false;
    };

    // The markers of the scope on the board now, with what a waiver of each said, as Collect() finds them
    std::unordered_map<std::string, wxString> waivers;

    for( PCB_MARKER* marker : aBoard.Markers() )
    {
        if( !isDrcMarker( marker ) || !aResult.m_codes.contains( marker->GetRCItem()->GetErrorCode() ) )
            continue;

        bool isInScope = aResult.m_scope.IsWholeBoard();

        if( !isInScope )
        {
            for( const KIID& id : marker->GetRCItem()->GetIDs() )
            {
                if( aResult.m_scope.GetIds().contains( id ) )
                {
                    isInScope = true;
                    break;
                }
            }
        }

        // A marker about an item edited since is the later run's to replace
        if( !isInScope || namesEditedItem( *marker->GetRCItem() ) )
            continue;

        if( marker->IsExcluded() )
        {
            DRC_EXCLUSION exclusion = DRC_EXCLUSION::FromMarker( *marker );
            waivers[exclusion.GetSortKey()] = exclusion.GetComment();
        }

        published.m_staleMarkerIds.push_back( marker->m_Uuid );
    }

    std::map<wxString, std::vector<DRC_RULE*>> rules;

    if( aEngine )
        rules = indexRules( *aEngine );

    for( size_t ii = 0; ii < aResult.m_markers.size(); ++ii )
    {
        std::unique_ptr<PCB_MARKER>& marker = aResult.m_markers[ii];
        const RC_ITEM&               item = *marker->GetRCItem();

        if( namesEditedItem( item ) )
            continue;

        bool isOnBoard = true;

        for( const KIID& id : item.GetIDs() )
        {
            if( id != niluuid && !aBoard.ResolveItem( id, true ) )
            {
                isOnBoard = false;
                break;
            }
        }

        if( !isOnBoard )
            continue;

        DRC_ITEM& drcItem = static_cast<DRC_ITEM&>( *marker->GetRCItem() );

        drcItem.RebindViolatingRule( ii < aResult.m_ruleKeys.size() ? findIn( rules, aResult.m_ruleKeys[ii] )
                                                                    : nullptr );
        drcItem.SetViolatingTest( nullptr );

        auto waiver = waivers.find( DRC_EXCLUSION::FromMarker( *marker ).GetSortKey() );

        if( waiver != waivers.end() )
            marker->SetExcluded( true, waiver->second );

        published.m_newMarkers.push_back( std::move( marker ) );
    }

    published.m_violationCount = static_cast<int>( published.m_newMarkers.size() );

    // What was left out is freed here, on the interface thread, which now owns the result
    aResult.m_markers.clear();
    aResult.m_ruleKeys.clear();

    return published;
}


std::unique_ptr<DRC_ONLINE_WORKER_RESULT> DRC_ONLINE_WORKER::runOnce( DRC_CHECK_BOARD&          aCheck,
                                                                      const DRC_ONLINE_PENDING& aScope,
                                                                      uint64_t aGeneration, EDA_UNITS aUnits,
                                                                      std::shared_ptr<DRC_ONLINE_PROGRESS> aProgress )
{
    auto result = std::make_unique<DRC_ONLINE_WORKER_RESULT>();

    result->m_generation = aGeneration;
    result->m_scope = aScope;
    result->m_codes = DRC_ONLINE_CHECK::OnlineCodes( aCheck.GetBoard()->GetDesignSettings() );

    DRC_ENGINE& engine = aCheck.GetEngine();

    // A phase per provider that runs on-line: the others have no item scope and never start
    int phases = 0;

    for( DRC_TEST_PROVIDER* provider : engine.GetTestProviders() )
        phases += provider->SupportsItemScope() ? 1 : 0;

    aProgress->SetNumPhases( std::max( 1, phases ) );

    DRC_ONLINE_RESULT found =
            DRC_ONLINE_CHECK::Collect( aCheck.GetBoard(), engine, aUnits, aScope, result->m_codes, *aProgress,
                                       [this]( int aCount )
                                       {
                                           m_violations = aCount;
                                       } );

    result->m_wasRun = found.m_wasRun;
    result->m_isIncomplete = found.m_isIncomplete;
    result->m_error = found.m_error;

    // The rule of each marker by key, now, while the engine's rules are alive: the engine reads its rules again on a
    // settings set, maybe before the interface takes this result.  Then no pointer into this engine leaves the thread.
    std::unordered_map<const DRC_RULE*, DRC_ONLINE_RULE_KEY> keys = DRC_ONLINE_RULE_KEY::KeysOf( engine );

    result->m_ruleKeys.reserve( found.m_newMarkers.size() );

    for( std::unique_ptr<PCB_MARKER>& marker : found.m_newMarkers )
    {
        DRC_ITEM& drcItem = static_cast<DRC_ITEM&>( *marker->GetRCItem() );
        auto      key = keys.find( drcItem.GetViolatingRule() );

        result->m_ruleKeys.push_back( key != keys.end() ? key->second : DRC_ONLINE_RULE_KEY() );
        drcItem.RebindViolatingRule( nullptr );
        drcItem.SetViolatingTest( nullptr );
    }

    result->m_markers = std::move( found.m_newMarkers );
    return result;
}


void DRC_ONLINE_WORKER::threadMain()
{
    // The runs' own pool, of half the machine's threads at the lowest priority (OPTIONS::m_poolPriority, which only
    // the tests change): a run on every core slows the interface thread and the renderer down severalfold however low
    // its priority, for they share the cores' caches, memory and, on most machines, the cores themselves
    // (hyperthreads).  Made first and freed last, after the copy.  Each thread notes the priority it then reads back.
    const unsigned int hardwareThreads = std::max( 1u, std::thread::hardware_concurrency() );
    const unsigned int runThreads = std::max( 1u, hardwareThreads / 2 );

    thread_pool pool( runThreads,
                      [this]
                      {
                          BS::this_thread::set_os_thread_priority( m_poolPriority );

                          std::optional<BS::os_thread_priority> priority = BS::this_thread::get_os_thread_priority();
                          std::lock_guard<std::mutex>           lock( m_mutex );
                          m_poolThreadPriorities.push_back( priority );
                      } );

    std::unique_ptr<DRC_CHECK_BOARD> check;
    std::exception_ptr               error;

    try
    {
        check = std::make_unique<DRC_CHECK_BOARD>( std::move( m_initialSettings ), std::move( m_initialItems ) );

        check->GetEngine().SetThreadPool( &pool );

        // Within that pool, its tasks are the only ones; the priority stays for an engine that shares a pool
        check->GetEngine().SetPoolPriority( BS::pr::low );
        check->GetEngine().SetViolationLimit( m_violationLimit );
    }
    catch( ... )
    {
        // The rules could not be read, or the copy could not be made: said by the first result
        error = std::current_exception();
    }

    m_initialSettings.reset();
    m_initialItems.reset();

    // Whether the engine's rules were read: a run on rules that failed to compile would check against none
    bool               isEngineUsable = !error;
    DRC_ONLINE_PENDING scope;
    uint64_t           generation = 0;

    auto publishError = [&]()
    {
        auto result = std::make_unique<DRC_ONLINE_WORKER_RESULT>();

        result->m_generation = generation;
        result->m_error = error;
        error = nullptr;

        std::lock_guard<std::mutex> lock( m_mutex );
        m_outbox.push_back( std::move( result ) );
    };

    if( error )
        publishError();

    while( true )
    {
        std::deque<INBOX_ENTRY> entries;

        {
            std::unique_lock<std::mutex> lock( m_mutex );

            if( m_inbox.empty() )
            {
                m_isBusy = false;
                m_settled.notify_all();
            }

            m_wake.wait( lock,
                         [this]()
                         {
                             return m_isStopping || !m_inbox.empty();
                         } );

            if( m_isStopping )
                break;

            m_isBusy = true;
            entries.swap( m_inbox );
        }

        // Everything queued, in order: the copy follows the board's edits one by one
        for( INBOX_ENTRY& entry : entries )
        {
            if( entry.m_generation )
                generation = entry.m_generation;

            scope.Merge( entry.m_scope );

            if( !check )
                continue;

            try
            {
                if( entry.m_changes )
                    check->Apply( std::move( entry.m_changes ) );

                if( entry.m_settings )
                {
                    isEngineUsable = false;
                    check->Apply( std::move( entry.m_settings ) );
                    isEngineUsable = true;
                }
            }
            catch( ... )
            {
                // A change applied halfway, or rules read again (a keepout area edited) that failed: the copy says
                // nothing until a settings set has been applied whole
                error = std::current_exception();
                isEngineUsable = false;
            }
        }

        // What it handed over was the interface's; it is freed here, on the thread that now owns it
        entries.clear();

        {
            std::lock_guard<std::mutex> lock( m_mutex );

            m_appliedGeneration = generation;

            // More arrived while these were applied: apply that too before running
            if( !m_inbox.empty() )
                continue;
        }

        if( error )
            publishError();

        if( !check )
        {
            scope.Clear();
            continue;
        }

        // An engine whose rules failed to compile says nothing; the scope waits for a settings set that mends them
        if( scope.IsEmpty() || !isEngineUsable )
            continue;

        auto      progress = std::make_shared<DRC_ONLINE_PROGRESS>();
        EDA_UNITS units = EDA_UNITS::MM;

        {
            std::lock_guard<std::mutex> lock( m_mutex );

            if( m_isStopping )
                break;

            if( !m_inbox.empty() )
                continue;

            m_progress = progress;
            m_isCancelledByPerson = false;
            m_violations = 0;
            ++m_runsStarted;
            units = m_units;
        }

        std::unique_ptr<DRC_ONLINE_WORKER_RESULT> result = runOnce( *check, scope, generation, units, progress );

        bool isSuperseded = false;

        {
            std::lock_guard<std::mutex> lock( m_mutex );

            m_progress.reset();

            if( m_isStopping )
                break;

            // Cancelled, and not by the person: by a change that has arrived since, whose run takes this run's scope
            // too.  What this run found is about a copy that is no longer the board, so it is dropped.
            isSuperseded = progress->IsCancelled() && !m_isCancelledByPerson && !result->m_error;

            if( isSuperseded )
            {
                ++m_runsSuperseded;
            }
            else
            {
                m_outbox.push_back( std::move( result ) );
                m_isCancelledByPerson = false;
            }
        }

        if( !isSuperseded )
            scope.Clear();

        // A superseded run's result is freed here, on the thread whose engine it came from
        result.reset();
    }

    // The copy and its engine are freed on this thread, which made them.  Results no one took are freed by the
    // destructor once this thread has ended.
    check.reset();
}

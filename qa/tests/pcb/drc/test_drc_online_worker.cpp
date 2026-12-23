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

/**
 * The on-line DRC worker (DRC_ONLINE_WORKER): on-line checks on a thread of their own, on a private copy of the board.
 *
 * The test thread plays the interface: it edits the board with commits, hands each commit's changes to the worker at
 * random points of the runs in flight, and now and then takes the results and puts them on the board as the editor
 * will.  When it stops and the worker has settled, the markers on the board must be what a batch run of the on-line
 * kinds reports on the final board, item for item, each pointing at the editor's own rule.  Destroying the worker in
 * the middle of a run must return about as fast as a cancelled run returns.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <wx/filefn.h>
#include <wx/filename.h>

#include <board.h>
#include <board_commit.h>
#include <board_design_settings.h>
#include <drc/drc_check_board.h>
#include <drc/drc_engine.h>
#include <drc/drc_exclusion.h>
#include <drc/drc_item.h>
#include <drc/drc_online_check.h>
#include <drc/drc_online_worker.h>
#include <drc/drc_rule.h>
#include <drc/drc_violation_overlay.h>
#include <footprint.h>
#include <netclass.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <settings/settings_manager.h>
#include <tool/tool_manager.h>
#include <zone.h>


namespace
{

using CLOCK = std::chrono::steady_clock;


double msSince( CLOCK::time_point aStart )
{
    return std::chrono::duration<double, std::milli>( CLOCK::now() - aStart ).count();
}


/// Sanitized builds run many times slower: fewer samples there, the same checks
constexpr bool isSanitized()
{
#if defined( __SANITIZE_ADDRESS__ ) || defined( __SANITIZE_THREAD__ )
    return true;
#elif defined( __has_feature )
#if __has_feature( address_sanitizer ) || __has_feature( thread_sanitizer )
    return true;
#else
    return false;
#endif
#else
    return false;
#endif
}


/**
 * Random numbers that are the same on every platform.  The standard fixes std::mt19937's output bit for bit, but not
 * what its uniform distributions make of it, and libstdc++, libc++ and MSVC differ: one seed made different edits on
 * each (#577).  So each number here is one draw of the engine, mapped by a remainder or a scale; the remainder's bias,
 * under 2^-11 for the widest range here, does not matter to a test.  The two coordinates of an offset are drawn in two
 * statements, since the order a function's arguments are evaluated in is unspecified, and compilers differ in it too.
 */
class PORTABLE_RANDOM
{
public:
    explicit PORTABLE_RANDOM( unsigned aSeed ) :
            m_engine( aSeed )
    {
    }

    /// An integer from \a aLow to \a aHigh, both included
    int Between( int aLow, int aHigh )
    {
        uint64_t span = static_cast<uint64_t>( static_cast<int64_t>( aHigh ) - aLow + 1 );
        return static_cast<int>( aLow + static_cast<int64_t>( m_engine() % span ) );
    }

    /// An index into a container of \a aSize items
    size_t Index( size_t aSize ) { return static_cast<size_t>( m_engine() % aSize ); }

    /// A fraction from 0 up to, not including, 1
    double Fraction() { return m_engine() / 4294967296.0; }

    /// A move of up to \a aReach each way on each axis
    VECTOR2I Offset( int aReach )
    {
        int x = Between( -aReach, aReach );
        int y = Between( -aReach, aReach );
        return VECTOR2I( x, y );
    }

private:
    std::mt19937 m_engine;
};


/// What a board listener hears of each commit, as the editor will hand it to the worker
struct CHANGE_RECORDER : public BOARD_LISTENER
{
    std::vector<BOARD_ITEM*> m_added;
    std::vector<BOARD_ITEM*> m_removed;
    std::vector<BOARD_ITEM*> m_changed;

    void OnBoardCompositeUpdate( BOARD&, std::vector<BOARD_ITEM*>& aAdded, std::vector<BOARD_ITEM*>& aRemoved,
                                 std::vector<BOARD_ITEM*>& aChanged ) override
    {
        m_added.insert( m_added.end(), aAdded.begin(), aAdded.end() );
        m_removed.insert( m_removed.end(), aRemoved.begin(), aRemoved.end() );
        m_changed.insert( m_changed.end(), aChanged.begin(), aChanged.end() );
    }

    void Clear()
    {
        m_added.clear();
        m_removed.clear();
        m_changed.clear();
    }
};


/// A violation as a marker or a batch run states it: code, items, layer, place, message and which rule decided it
std::string violationKey( const DRC_ITEM& aItem, const VECTOR2I& aPosition, int aLayer )
{
    std::vector<std::string> ids;

    for( const KIID& id : aItem.GetIDs() )
        ids.push_back( id.AsStdString() );

    std::sort( ids.begin(), ids.end() );

    std::string key = std::to_string( aItem.GetErrorCode() );

    for( const std::string& id : ids )
        key += " " + id;

    char rule[32];
    snprintf( rule, sizeof( rule ), "%p", static_cast<const void*>( aItem.GetViolatingRule() ) );

    key += " layer " + std::to_string( aLayer );
    key += " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y );
    key += " rule " + std::string( rule ) + " '" + aItem.GetRuleIdentity().m_name.ToStdString() + "'";
    key += " " + aItem.GetErrorMessage( false ).ToStdString();
    return key;
}


struct ONLINE_WORKER_FIXTURE
{
    SETTINGS_MANAGER                         m_settingsManager;
    std::unique_ptr<BOARD>                   m_board;
    TOOL_MANAGER                             m_toolManager;
    CHANGE_RECORDER                          m_recorder;
    std::unique_ptr<DRC_ONLINE_WORKER>       m_worker;
    wxFileName                               m_rulesPath;
    std::vector<std::unique_ptr<BOARD_ITEM>> m_removed;
    std::vector<wxFileName>                  m_tempFiles;
    int                                      m_commitFlags = SKIP_UNDO | SKIP_TEARDROPS;
    int                                      m_resultsPublished = 0;
    int                                      m_rulesEdits = 0;

    // Each case says when it starts and ends (ctest gives the group the message log level), so a run that times out
    // shows which case it was in (#1043)
    ONLINE_WORKER_FIXTURE()
    {
        BOOST_TEST_MESSAGE( "case start: " << boost::unit_test::framework::current_test_case().p_name.get() );
    }

    ~ONLINE_WORKER_FIXTURE()
    {
        m_worker.reset();

        if( m_board )
            m_board->RemoveListener( &m_recorder );

        for( const wxFileName& file : m_tempFiles )
            wxRemoveFile( file.GetFullPath() );

        BOOST_TEST_MESSAGE( "case end: " << boost::unit_test::framework::current_test_case().p_name.get() );
    }

    DRC_ENGINE& engine() { return *m_board->GetDesignSettings().m_DRCEngine; }

    void load( const wxString& aRelativePath, bool aCrowd )
    {
        m_worker.reset();

        if( m_board )
            m_board->RemoveListener( &m_recorder );

        m_removed.clear();
        KI_TEST::LoadBoard( m_settingsManager, aRelativePath, m_board );
        m_toolManager.SetEnvironment( m_board.get(), nullptr, nullptr, nullptr, nullptr );

        m_rulesPath = wxFileName( KI_TEST::GetPcbnewTestDataDir() + aRelativePath.ToStdString() + ".kicad_dru" );

        if( !m_rulesPath.FileExists() )
            m_rulesPath = wxFileName();

        if( aCrowd )
        {
            // The demos are clean: crowd the board, so that there are violations of every copper kind to replace
            PORTABLE_RANDOM random( 290 );
            int             reach = pcbIUScale.mmToIU( 1.5 );

            for( FOOTPRINT* footprint : m_board->Footprints() )
                footprint->Move( random.Offset( reach ) );

            for( PCB_TRACK* track : m_board->Tracks() )
                track->Move( random.Offset( reach ) );

            m_board->BuildConnectivity();
            m_board->IncrementTimeStamp();
        }

        engine().InitEngine( m_rulesPath );
        engine().SetViolationLimit( 10000000 );
        m_board->AddListener( &m_recorder );
    }

    /// The worker's runs at normal priority, unless \a aIsAtProductPriority: at the lowest, the product's, a busy
    /// machine starves them, and a suite that took 83 s took 45 minutes beside twelve busy threads (#1043)
    void startWorker( bool aIsAtProductPriority = false )
    {
        DRC_ONLINE_WORKER::OPTIONS options;
        options.m_violationLimit = 10000000;

        if( !aIsAtProductPriority )
            options.m_poolPriority = BS::os_thread_priority::normal;

        m_worker = DRC_ONLINE_WORKER::Start( *m_board, m_rulesPath, options );
    }

    /// Push a commit and hand what the listener heard of it to the worker, as the editor will
    void push( BOARD_COMMIT& aCommit )
    {
        aCommit.Push( wxT( "Edit" ), m_commitFlags );
        handOver();
    }

    void handOver()
    {
        DRC_ONLINE_PENDING scope;
        scope.AddEdit( m_recorder.m_added, m_recorder.m_removed, m_recorder.m_changed );

        // An edit to a keepout area changes the implicit rules: the editor's engine reads them again, as the tool
        // does before its next run, and every marker's rule is then named again by a whole-board run
        bool isRulesEdit = false;

        for( const std::vector<BOARD_ITEM*>* list :
             { &m_recorder.m_added, &m_recorder.m_removed, &m_recorder.m_changed } )
            isRulesEdit |= std::any_of( list->begin(), list->end(), &DRC_ENGINE::IsImplicitRuleSource );

        if( isRulesEdit )
        {
            engine().InitEngine( m_rulesPath );
            scope.AddWholeBoard();
            ++m_rulesEdits;
        }

        m_worker->SubmitChanges( DRC_CHECK_BOARD_CHANGES::Capture( *m_board, m_recorder.m_added, m_recorder.m_removed,
                                                                   m_recorder.m_changed ),
                                 scope );
        m_recorder.Clear();
    }

    void requestWholeBoard()
    {
        DRC_ONLINE_PENDING whole;
        whole.AddWholeBoard();
        m_worker->RequestRun( whole );
    }

    /// Take every result waiting and put it on the board, as the editor's timer will
    int publishWaiting()
    {
        int count = 0;

        while( std::unique_ptr<DRC_ONLINE_WORKER_RESULT> result = m_worker->TakeResult() )
        {
            BOOST_CHECK_MESSAGE( !result->m_error, "a run of the worker failed" );

            DRC_ONLINE_RESULT published = m_worker->Publish( *m_board, &engine(), *result );
            DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), published );
            ++count;
        }

        m_resultsPublished += count;
        return count;
    }

    /// Wait until a run is in flight and at least \a aFraction through, or the worker has settled
    void waitForRunAt( double aFraction, std::chrono::milliseconds aTimeout )
    {
        CLOCK::time_point start = CLOCK::now();

        while( CLOCK::now() - start < aTimeout )
        {
            DRC_ONLINE_WORKER_STATE state = m_worker->GetState();

            if( state.m_isSettled || ( state.m_isRunning && state.m_fraction >= aFraction ) )
                return;

            std::this_thread::sleep_for( std::chrono::microseconds( 500 ) );
        }
    }

    std::multiset<std::string> markersOnBoard()
    {
        std::multiset<std::string> keys;
        std::set<const DRC_RULE*>  editorRules;

        for( const std::shared_ptr<DRC_RULE>& rule : engine().GetRules() )
            editorRules.insert( rule.get() );

        for( PCB_MARKER* marker : m_board->Markers() )
        {
            const DRC_ITEM& item = static_cast<const DRC_ITEM&>( *marker->GetRCItem() );

            // Decision 47: a marker on the board points only into the editor's own engine
            BOOST_CHECK( !item.GetViolatingRule() || editorRules.contains( item.GetViolatingRule() ) );
            BOOST_CHECK( !item.GetViolatingTest() );

            keys.insert( violationKey( item, marker->GetPos(), marker->GetLayer() ) );
        }

        return keys;
    }

    /// What a batch run of the editor's engine reports of the on-line codes on the board as it is now
    std::multiset<std::string> batchRun()
    {
        std::unordered_set<int>    codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );
        std::multiset<std::string> keys;

        engine().SetViolationHandler(
                [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                     const std::function<void( PCB_MARKER* )>& )
                {
                    if( codes.contains( aItem->GetErrorCode() ) )
                        keys.insert( violationKey( *aItem, aPosition, aLayer ) );
                } );

        engine().RunTests( EDA_UNITS::MM, false, false );
        engine().ClearViolationHandler();
        return keys;
    }

    /// Report what is in one set and not the other, a few of each
    static bool reportDifference( const std::multiset<std::string>& aExpected,
                                  const std::multiset<std::string>& aFound )
    {
        if( aExpected == aFound )
            return true;

        std::vector<std::string> onlyExpected;
        std::vector<std::string> onlyFound;

        std::set_difference( aExpected.begin(), aExpected.end(), aFound.begin(), aFound.end(),
                             std::back_inserter( onlyExpected ) );
        std::set_difference( aFound.begin(), aFound.end(), aExpected.begin(), aExpected.end(),
                             std::back_inserter( onlyFound ) );

        BOOST_TEST_MESSAGE( onlyExpected.size()
                            << " only in the batch run, " << onlyFound.size() << " only on the board" );

        for( size_t ii = 0; ii < std::min<size_t>( 5, onlyExpected.size() ); ++ii )
            BOOST_TEST_MESSAGE( "  batch only: " << onlyExpected[ii] );

        for( size_t ii = 0; ii < std::min<size_t>( 5, onlyFound.size() ); ++ii )
            BOOST_TEST_MESSAGE( "  board only: " << onlyFound[ii] );

        return false;
    }

    /// Change the default net class's clearance, as board setup does, and hand the settings to the worker
    void changeClearance( int aDelta )
    {
        BOARD_DESIGN_SETTINGS&    settings = m_board->GetDesignSettings();
        std::shared_ptr<NETCLASS> defaultClass = settings.m_NetSettings->GetDefaultNetclass();

        defaultClass->SetClearance( defaultClass->GetClearance() + aDelta );
        settings.m_NetSettings->ClearAllCaches();
        m_board->SynchronizeNetsAndNetClasses( false );
        engine().InitEngine( m_rulesPath );

        DRC_ONLINE_PENDING whole;
        whole.AddWholeBoard();
        m_worker->SubmitSettings( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ), whole );
    }

    /**
     * Edit the board at random, handing each commit to the worker at a random point of the run in flight, and take
     * results now and then; then let the worker settle and compare the board's markers with a batch run.
     */
    void editWhileRunning( const std::string& aName, unsigned aSeed, int aEdits )
    {
        PORTABLE_RANDOM            random( aSeed );
        int                        reach = pcbIUScale.mmToIU( 1.0 );
        std::vector<BOARD_ITEM*>   deleted;
        std::vector<ZONE*>         keepouts;
        std::map<std::string, int> kinds;

        auto pick = [&]( auto& aContainer )
        {
            return aContainer[random.Index( aContainer.size() )];
        };

        startWorker();
        requestWholeBoard();

        CLOCK::time_point start = CLOCK::now();

        for( int edit = 0; edit < aEdits; ++edit )
        {
            // A settings set now and then, and a whole-board request, so that long runs are in flight to interrupt
            if( edit % 25 == 12 )
            {
                changeClearance( pcbIUScale.mmToIU( edit % 50 == 12 ? 0.05 : -0.05 ) );
                ++kinds["change the clearance"];
            }
            else if( edit % 10 == 4 )
            {
                requestWholeBoard();
                ++kinds["whole board"];
            }

            switch( random.Between( 0, 8 ) )
            {
            case 0:
            {
                FOOTPRINT*   footprint = pick( m_board->Footprints() );
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( footprint );
                footprint->Move( random.Offset( reach ) );
                push( commit );
                ++kinds["move a footprint"];
                break;
            }

            case 1:
            case 2:
            {
                PCB_TRACK*   track = pick( m_board->Tracks() );
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( track );
                track->Move( random.Offset( reach ) );
                push( commit );
                ++kinds["move a track"];
                break;
            }

            case 3:
            {
                FOOTPRINT*   footprint = pick( m_board->Footprints() );
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Modify( footprint );
                footprint->Rotate( footprint->GetPosition(), ANGLE_90 );
                push( commit );
                ++kinds["rotate a footprint"];
                break;
            }

            case 4:
            {
                BOARD_ITEM*  track = pick( m_board->Tracks() );
                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Remove( track );
                push( commit );
                m_removed.emplace_back( track );
                deleted.push_back( track );
                ++kinds["delete a track"];
                break;
            }

            case 5:
            {
                if( deleted.empty() )
                    break;

                BOARD_ITEM* item = deleted.back();
                deleted.pop_back();

                auto it = std::find_if( m_removed.begin(), m_removed.end(),
                                        [&]( const std::unique_ptr<BOARD_ITEM>& aRemoved )
                                        {
                                            return aRemoved.get() == item;
                                        } );

                BOOST_REQUIRE( it != m_removed.end() );
                it->release();
                m_removed.erase( it );
                item->ClearFlags( STRUCT_DELETED | UR_TRANSIENT );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( item );
                push( commit );
                ++kinds["undo a delete"];
                break;
            }

            case 6:
            {
                PCB_TRACK* existing = pick( m_board->Tracks() );

                if( existing->Type() != PCB_TRACE_T )
                    break;

                PCB_TRACK* track = new PCB_TRACK( m_board.get() );
                track->SetLayer( existing->GetLayer() );
                track->SetNet( existing->GetNet() );
                track->SetWidth( existing->GetWidth() );
                track->SetStart( existing->GetStart() );
                track->SetEnd( existing->GetStart() + random.Offset( reach ) );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( track );
                push( commit );
                ++kinds["add a track"];
                break;
            }

            case 7:
            {
                // A keepout area of the board's own over a footprint, which the engine makes an implicit rule of
                FOOTPRINT* under = pick( m_board->Footprints() );
                BOX2I      area = under->GetBoundingBox();
                ZONE*      keepout = new ZONE( m_board.get() );

                keepout->SetIsRuleArea( true );
                keepout->SetZoneName( wxString::Format( wxS( "K5 keepout %d" ), edit ) );
                keepout->SetLayer( under->GetLayer() );
                keepout->SetDoNotAllowTracks( true );
                keepout->SetDoNotAllowVias( true );
                keepout->SetDoNotAllowZoneFills( true );
                keepout->SetDoNotAllowPads( false );
                keepout->SetDoNotAllowFootprints( false );
                keepout->AppendCorner( area.GetOrigin(), -1 );
                keepout->AppendCorner( VECTOR2I( area.GetRight(), area.GetTop() ), -1 );
                keepout->AppendCorner( area.GetEnd(), -1 );
                keepout->AppendCorner( VECTOR2I( area.GetLeft(), area.GetBottom() ), -1 );

                BOARD_COMMIT commit( &m_toolManager, true, false );
                commit.Add( keepout );
                push( commit );
                keepouts.push_back( keepout );
                ++kinds["add a keepout area"];
                break;
            }

            case 8:
            {
                if( keepouts.empty() )
                    break;

                ZONE*        keepout = keepouts.back();
                BOARD_COMMIT commit( &m_toolManager, true, false );

                // Move it, or take it off
                if( random.Fraction() < 0.5 )
                {
                    commit.Modify( keepout );
                    keepout->Move( random.Offset( reach ) );
                    push( commit );
                    ++kinds["move a keepout area"];
                }
                else
                {
                    commit.Remove( keepout );
                    push( commit );
                    m_removed.emplace_back( keepout );
                    keepouts.pop_back();
                    ++kinds["delete a keepout area"];
                }

                break;
            }

            default: break;
            }

            // The next edit comes at once, after a moment, or once the run in flight is some way through
            switch( random.Between( 0, 3 ) )
            {
            case 0: break;
            case 1: std::this_thread::sleep_for( std::chrono::milliseconds( random.Between( 0, 20 ) ) ); break;
            default: waitForRunAt( random.Fraction(), std::chrono::seconds( 5 ) ); break;
            }

            // The interface's timer: sometimes there, sometimes not yet
            if( random.Fraction() < 0.4 )
                publishWaiting();

            // The box reads the progress
            DRC_ONLINE_WORKER_STATE state = m_worker->GetState();
            BOOST_CHECK( state.m_fraction >= 0.0 && state.m_fraction <= 1.0 );
        }

        double editsMs = msSince( start );

        start = CLOCK::now();
        BOOST_REQUIRE_MESSAGE( m_worker->WaitUntilSettled( std::chrono::minutes( 10 ) ), "the worker never settled" );
        double settleMs = msSince( start );

        publishWaiting();
        BOOST_CHECK( m_worker->GetState().m_isSettled );

        DRC_ONLINE_WORKER_STATE state = m_worker->GetState();

        std::multiset<std::string> expected = batchRun();
        std::multiset<std::string> found = markersOnBoard();

        std::string what;

        for( const auto& [kind, count] : kinds )
            what += " " + kind + " " + std::to_string( count ) + ",";

        BOOST_TEST_MESSAGE(
                aName << ": " << aEdits << " edits (" << what << ") in " << editsMs << " ms, settled " << settleMs
                      << " ms later; " << state.m_runsStarted << " runs, " << state.m_runsSuperseded << " superseded, "
                      << m_rulesEdits << " edits to implicit rules, " << m_resultsPublished << " results published; "
                      << expected.size() << " violations in the batch run, " << found.size()
                      << " markers on the board; " << m_worker->GetEdits().Size() << " edits still remembered" );

        BOOST_CHECK( !expected.empty() );
        BOOST_CHECK_MESSAGE( reportDifference( expected, found ),
                             aName << ": the board's markers differ from a batch run on the final board" );

        // Runs were interrupted, or the test proved nothing about edits during runs
        BOOST_CHECK( state.m_runsSuperseded > 0 );
        BOOST_CHECK_EQUAL( m_worker->GetEdits().Size(), 0u );
    }
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRCOnlineWorker )


// Random edits at random points of the runs in flight: once the edits stop and the worker settles, the markers on the
// board are what a batch run on the final board reports.  On a crowded demo, then on one whose pads have teardrops,
// which every commit updates.
BOOST_FIXTURE_TEST_CASE( MarkersAfterEditsDuringRunsEqualABatchRun, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer", true );
    editWhileRunning( "pic_programmer", 340, isSanitized() ? 60 : 150 );

    m_resultsPublished = 0;
    m_rulesEdits = 0;
    m_commitFlags = SKIP_UNDO;
    load( "../../../demos/complex_hierarchy/complex_hierarchy", true );
    editWhileRunning( "complex_hierarchy with teardrops", 341, isSanitized() ? 60 : 150 );
}


// A commit's teardrops are heard by the board's listeners with the commit's own items, so a copy kept by what they
// hear has them too.
/**
 * A provider that counts through an empty list reports 0 / 0, and a count past the end is more than done.  Whatever a
 * provider reports, a reader of the progress sees a number from 0 to 1, never a NaN: the status box shows it.
 */
BOOST_AUTO_TEST_CASE( TheProgressFractionStaysFromZeroToOneWhateverIsReported )
{
    const double notANumber = std::numeric_limits<double>::quiet_NaN();
    const double infinity = std::numeric_limits<double>::infinity();

    for( double reported : { notANumber, infinity, -infinity, -0.5, 0.0, 0.5, 1.0, 7.0 } )
    {
        for( int numPhases : { 1, 3 } )
        {
            for( int maxProgress : { 0, 4 } )
            {
                DRC_ONLINE_PROGRESS progress;
                progress.SetNumPhases( numPhases );
                progress.SetMaxProgress( maxProgress );
                progress.SetCurrentProgress( reported );

                for( int count = 0; count < 9; ++count )
                {
                    const double fraction = progress.GetFraction();

                    BOOST_CHECK_MESSAGE( fraction >= 0.0 && fraction <= 1.0,
                                         "reported " << reported << ", " << numPhases << " phases, max " << maxProgress
                                                     << ", count " << count << " gave " << fraction );
                    progress.AdvanceProgress();
                }
            }
        }
    }
}


/// On-line DRC yields to everything else on the machine: a worker made as the editor makes it runs its pool's threads
/// at the lowest priority.  The suite's own workers run theirs at normal priority (startWorker()), and this pins that
/// only they do (#1043).
BOOST_FIXTURE_TEST_CASE( AWorkerAsTheEditorMakesItRunsAtTheLowestPriority, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/complex_hierarchy/complex_hierarchy", false );

    auto prioritiesOfARun = [&]( bool aIsAtProductPriority )
    {
        startWorker( aIsAtProductPriority );
        requestWholeBoard();
        BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );
        m_worker->TakeResult();

        std::vector<std::optional<BS::os_thread_priority>> priorities = m_worker->GetPoolThreadPriorities();
        m_worker.reset();
        return priorities;
    };

    const std::vector<std::optional<BS::os_thread_priority>> product = prioritiesOfARun( true );
    const std::vector<std::optional<BS::os_thread_priority>> suite = prioritiesOfARun( false );

    BOOST_REQUIRE( !product.empty() );
    BOOST_REQUIRE( !suite.empty() );

    for( const std::optional<BS::os_thread_priority>& priority : product )
        BOOST_CHECK( priority == BS::os_thread_priority::lowest );

    for( const std::optional<BS::os_thread_priority>& priority : suite )
        BOOST_CHECK( priority == BS::os_thread_priority::normal );
}


BOOST_FIXTURE_TEST_CASE( TheTeardropsACommitUpdatesAreHeard, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/complex_hierarchy/complex_hierarchy", false );
    m_commitFlags = SKIP_UNDO;

    auto check = DRC_CHECK_BOARD::Build( *m_board, m_rulesPath );

    auto teardropIds = []( const BOARD& aBoard )
    {
        std::set<KIID> ids;

        for( const ZONE* zone : aBoard.Zones() )
        {
            if( zone->IsTeardropArea() )
                ids.insert( zone->m_Uuid );
        }

        return ids;
    };

    int heard = 0;

    // Moving a track that meets a pad with teardrops makes the commit fit new teardrops to it
    for( size_t ii = 0; ii < m_board->Tracks().size() && heard == 0; ii += 7 )
    {
        PCB_TRACK*   track = m_board->Tracks()[ii];
        BOARD_COMMIT commit( &m_toolManager, true, false );
        commit.Modify( track );
        track->Move( VECTOR2I( pcbIUScale.mmToIU( 0.05 ), 0 ) );
        commit.Push( wxT( "Edit" ), m_commitFlags );

        for( BOARD_ITEM* item : m_recorder.m_added )
            heard += item->Type() == PCB_ZONE_T && static_cast<ZONE*>( item )->IsTeardropArea();

        check->Apply( DRC_CHECK_BOARD_CHANGES::Capture( *m_board, m_recorder.m_added, m_recorder.m_removed,
                                                        m_recorder.m_changed ) );
        BOOST_TEST_MESSAGE( "heard " << m_recorder.m_added.size() << " added, " << m_recorder.m_removed.size()
                                     << " removed, " << m_recorder.m_changed.size() << " changed" );
        m_recorder.Clear();

        std::set<KIID>    onBoard = teardropIds( *m_board );
        std::set<KIID>    onCopy = teardropIds( *check->GetBoard() );
        std::vector<KIID> onlyBoard, onlyCopy;
        std::set_difference( onBoard.begin(), onBoard.end(), onCopy.begin(), onCopy.end(),
                             std::back_inserter( onlyBoard ) );
        std::set_difference( onCopy.begin(), onCopy.end(), onBoard.begin(), onBoard.end(),
                             std::back_inserter( onlyCopy ) );
        BOOST_TEST_MESSAGE( onlyBoard.size()
                            << " teardrops only on the board, " << onlyCopy.size() << " only on the copy" );
        BOOST_CHECK( onBoard == onCopy );
    }

    BOOST_TEST_MESSAGE( heard << " teardrops heard; " << teardropIds( *m_board ).size() << " on the board" );
    BOOST_CHECK( heard > 0 );
}


// Decision 46: a result speaks only for ids no edit has touched since its generation; a new marker naming an item no
// longer on the board is dropped; a waiver is kept.  Decision 47: each new marker's rule is the editor's own, found by
// the rule's identity, or none, and its provider is none.
BOOST_FIXTURE_TEST_CASE( PublishingSpeaksOnlyForWhatWasNotEditedSince, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer", true );

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( m_board->GetDesignSettings() );
    DRC_ONLINE_PENDING      whole;
    whole.AddWholeBoard();

    // The board's markers, as a first run left them
    {
        DRC_ONLINE_PROGRESS progress;
        DRC_ONLINE_RESULT   first =
                DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, whole, codes, progress, nullptr );
        DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), first );
    }

    BOOST_REQUIRE( m_board->Markers().size() > 10 );

    // A result as the worker makes it: found by an engine like the editor's, then its rules by key and no pointers
    auto makeResult = [&]( uint64_t aGeneration, std::vector<const DRC_RULE*>* aRules )
    {
        DRC_ONLINE_PROGRESS progress;
        DRC_ONLINE_RESULT   found =
                DRC_ONLINE_CHECK::Collect( m_board.get(), engine(), EDA_UNITS::MM, whole, codes, progress, nullptr );

        auto keys = DRC_ONLINE_RULE_KEY::KeysOf( engine() );
        auto result = std::make_unique<DRC_ONLINE_WORKER_RESULT>();

        result->m_generation = aGeneration;
        result->m_scope = whole;
        result->m_codes = codes;
        result->m_wasRun = true;

        for( std::unique_ptr<PCB_MARKER>& marker : found.m_newMarkers )
        {
            DRC_ITEM& item = static_cast<DRC_ITEM&>( *marker->GetRCItem() );

            if( aRules )
                aRules->push_back( item.GetViolatingRule() );

            auto key = keys.find( item.GetViolatingRule() );
            result->m_ruleKeys.push_back( key != keys.end() ? key->second : DRC_ONLINE_RULE_KEY() );
            item.RebindViolatingRule( nullptr );
            result->m_markers.push_back( std::move( marker ) );
        }

        return result;
    };

    std::vector<const DRC_RULE*> rules;
    auto                         result = makeResult( 5, &rules );
    size_t                       total = result->m_markers.size();

    BOOST_REQUIRE_EQUAL( total, m_board->Markers().size() );

    // What each marker names, and the rule each was decided by, by its sort key
    std::map<std::string, const DRC_RULE*> ruleOf;

    for( size_t ii = 0; ii < total; ++ii )
        ruleOf[DRC_EXCLUSION::FromMarker( *result->m_markers[ii] ).GetSortKey()] = rules[ii];

    const KIID edited = result->m_markers[0]->GetRCItem()->GetMainItemID();
    const KIID editedBefore = result->m_markers[total - 1]->GetRCItem()->GetMainItemID();

    auto names = [&]( const PCB_MARKER& aMarker, const KIID& aId )
    {
        const std::vector<KIID>& ids = aMarker.GetRCItem()->GetIDs();
        return std::find( ids.begin(), ids.end(), aId ) != ids.end();
    };

    // An item the result names is gone from the board, by no edit the result hears of (a reload, say)
    BOARD_ITEM* gone = nullptr;

    for( size_t ii = total / 2; ii < total && !gone; ++ii )
    {
        for( const KIID& id : result->m_markers[ii]->GetRCItem()->GetIDs() )
        {
            BOARD_ITEM* item = m_board->ResolveItem( id, true );

            if( !gone && item && item->GetParent() == m_board.get() && item->Type() != PCB_FOOTPRINT_T && id != edited
                && id != editedBefore )
            {
                gone = item;
            }
        }
    }

    BOOST_REQUIRE( gone );
    const KIID goneId = gone->m_Uuid;
    m_board->Remove( gone );
    m_removed.emplace_back( gone );

    // A waiver on a marker that is replaced, and one on a marker that stays
    PCB_MARKER* waived = nullptr;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        if( !waived && !names( *marker, edited ) && !names( *marker, goneId ) )
            waived = marker;
    }

    BOOST_REQUIRE( waived );
    waived->SetExcluded( true, wxS( "accepted by the designer" ) );
    std::string waivedKey = DRC_EXCLUSION::FromMarker( *waived ).GetSortKey();

    DRC_ONLINE_EDITS edits;
    edits.NoteEdit( { edited }, 6 );
    edits.NoteEdit( { editedBefore }, 4 );

    std::set<KIID> markersBefore;

    for( PCB_MARKER* marker : m_board->Markers() )
        markersBefore.insert( marker->m_Uuid );

    DRC_ONLINE_RESULT published = DRC_ONLINE_WORKER::Prepare( *m_board, &engine(), *result, edits );

    // Stale: every marker of the board but those naming the edited item
    std::set<KIID> stale( published.m_staleMarkerIds.begin(), published.m_staleMarkerIds.end() );
    size_t         keptOnBoard = 0;

    for( PCB_MARKER* marker : m_board->Markers() )
    {
        bool isStale = stale.contains( marker->m_Uuid );
        BOOST_CHECK_EQUAL( isStale, !names( *marker, edited ) );
        keptOnBoard += !isStale;
    }

    BOOST_CHECK( keptOnBoard > 0 );

    // New: every marker found but those naming the edited item or the item that is gone
    size_t expectedNew = 0;
    size_t waivedNew = 0;

    for( PCB_MARKER* marker : m_board->Markers() )
        expectedNew += !names( *marker, edited ) && !names( *marker, goneId );

    BOOST_CHECK_EQUAL( published.m_newMarkers.size(), expectedNew );
    BOOST_CHECK( published.m_newMarkers.size() < total );

    for( const std::unique_ptr<PCB_MARKER>& marker : published.m_newMarkers )
    {
        const DRC_ITEM& item = static_cast<const DRC_ITEM&>( *marker->GetRCItem() );
        std::string     key = DRC_EXCLUSION::FromMarker( *marker ).GetSortKey();

        BOOST_CHECK( !names( *marker, edited ) );
        BOOST_CHECK( !names( *marker, goneId ) );
        BOOST_CHECK( item.GetViolatingRule() == ruleOf[key] );
        BOOST_CHECK( item.GetRuleIdentity() == DRC_RULE_IDENTITY::FromRule( ruleOf[key] ) );
        BOOST_CHECK( !item.GetViolatingTest() );

        if( key == waivedKey )
        {
            ++waivedNew;
            BOOST_CHECK( marker->IsExcluded() );
            BOOST_CHECK( marker->GetComment() == wxS( "accepted by the designer" ) );
        }
        else
        {
            BOOST_CHECK( !marker->IsExcluded() );
        }
    }

    // Two violations can share a sort key: each found again is waived again
    BOOST_CHECK( waivedNew >= 1 );

    // Nothing of the board was touched: the caller puts it on the board
    std::set<KIID> markersAfter;

    for( PCB_MARKER* marker : m_board->Markers() )
        markersAfter.insert( marker->m_Uuid );

    BOOST_CHECK( markersBefore == markersAfter );

    // A rule the editor's engine has not got resolves to none, and keeps its identity
    {
        auto other = makeResult( 7, nullptr );

        for( DRC_ONLINE_RULE_KEY& key : other->m_ruleKeys )
            key.m_name += wxS( " that the editor has not read" );

        DRC_ONLINE_EDITS  none;
        DRC_ONLINE_RESULT unresolved = DRC_ONLINE_WORKER::Prepare( *m_board, &engine(), *other, none );

        size_t withIdentity = 0;

        for( const std::unique_ptr<PCB_MARKER>& marker : unresolved.m_newMarkers )
        {
            const DRC_ITEM& item = static_cast<const DRC_ITEM&>( *marker->GetRCItem() );
            BOOST_CHECK( !item.GetViolatingRule() );
            withIdentity += item.GetRuleIdentity().m_kind != DRC_RULE_IDENTITY::KIND::NONE;
        }

        BOOST_CHECK( withIdentity > 0 );
    }

    // After a settings set whose scope was the whole board, an older result says nothing
    {
        auto             older = makeResult( 7, nullptr );
        DRC_ONLINE_EDITS settingsSince;
        settingsSince.NoteWholeBoardEdit( 8 );

        DRC_ONLINE_RESULT nothing = DRC_ONLINE_WORKER::Prepare( *m_board, &engine(), *older, settingsSince );
        BOOST_CHECK( nothing.m_staleMarkerIds.empty() );
        BOOST_CHECK( nothing.m_newMarkers.empty() );
        BOOST_CHECK( older->m_markers.empty() );
    }

    // The editor forgets what no later result can ask about
    DRC_ONLINE_EDITS forgetting;
    forgetting.NoteEdit( { edited }, 6 );
    forgetting.NoteEdit( { editedBefore }, 4 );
    forgetting.ForgetUpTo( 5 );
    BOOST_CHECK_EQUAL( forgetting.Size(), 1u );
    BOOST_CHECK( forgetting.IsEditedSince( edited, 5 ) );
    BOOST_CHECK( !forgetting.IsEditedSince( edited, 6 ) );
}


// The person's cancel stops the run in flight and its result says incomplete; the next scope runs whole.  A settings
// set whose rules do not compile is reported in a result, and nothing runs until a settings set mends them.
BOOST_FIXTURE_TEST_CASE( CancelAndABadRulesFileAreResultsNotSurprises, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer", true );
    startWorker();

    requestWholeBoard();
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );

    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> complete = m_worker->TakeResult();
    BOOST_REQUIRE( complete );
    BOOST_CHECK( complete->m_wasRun );
    BOOST_CHECK( !complete->m_isIncomplete );
    BOOST_CHECK( !complete->m_markers.empty() );
    BOOST_CHECK_EQUAL( complete->m_markers.size(), complete->m_ruleKeys.size() );

    // No pointer into the worker's engine leaves its thread
    for( const std::unique_ptr<PCB_MARKER>& marker : complete->m_markers )
    {
        const DRC_ITEM& item = static_cast<const DRC_ITEM&>( *marker->GetRCItem() );
        BOOST_CHECK( !item.GetViolatingRule() );
        BOOST_CHECK( !item.GetViolatingTest() );
    }

    // Cancel as soon as a run is in flight
    bool isCancelled = false;

    for( int attempt = 0; attempt < 20 && !isCancelled; ++attempt )
    {
        requestWholeBoard();
        waitForRunAt( 0.0, std::chrono::seconds( 30 ) );

        if( m_worker->GetState().m_isRunning )
        {
            m_worker->Cancel();
            BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );

            std::unique_ptr<DRC_ONLINE_WORKER_RESULT> cancelled = m_worker->TakeResult();
            BOOST_REQUIRE( cancelled );
            isCancelled = cancelled->m_isIncomplete;
        }
        else
        {
            m_worker->TakeResult();
        }
    }

    BOOST_CHECK( isCancelled );
    BOOST_CHECK( !m_worker->TakeResult() );

    // Rules that do not compile: an error in a result, and no run until they are mended
    wxFileName badRules( wxFileName::CreateTempFileName( wxS( "online_worker" ) ) );
    m_tempFiles.push_back( badRules );
    badRules.SetExt( wxS( "kicad_dru" ) );
    m_tempFiles.push_back( badRules );

    {
        std::ofstream out( badRules.GetFullPath().ToStdString() );
        out << "(version 1)\n(rule \"unfinished\"\n   (constraint clearance (min 0.2mm))\n   (condition \"A.Type "
               "==\"\n";
    }

    DRC_ONLINE_PENDING whole;
    whole.AddWholeBoard();
    m_worker->SubmitSettings( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, badRules ), whole );
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );

    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> failed = m_worker->TakeResult();
    BOOST_REQUIRE( failed );
    BOOST_CHECK( failed->m_error );
    BOOST_CHECK( !failed->m_wasRun );
    BOOST_CHECK( !m_worker->TakeResult() );

    requestWholeBoard();
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );
    BOOST_CHECK( !m_worker->TakeResult() );

    m_worker->SubmitSettings( DRC_CHECK_BOARD_SETTINGS::Capture( *m_board, m_rulesPath ), whole );
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );

    std::unique_ptr<DRC_ONLINE_WORKER_RESULT> mended = m_worker->TakeResult();
    BOOST_REQUIRE( mended );
    BOOST_CHECK( mended->m_wasRun );
    BOOST_CHECK( !mended->m_error );
    BOOST_CHECK_EQUAL( mended->m_markers.size(), complete->m_markers.size() );

    // Destroyed at once, still building its copy, with work queued
    startWorker();
    requestWholeBoard();
    m_worker.reset();
}


// #492: a run canceled part-way after a change of rules leaves the board as it was.  The markers on the board and the
// objects the overlay marks as violating are those from before the run: what the partial run found is dropped, and
// nothing of it is mixed with the markers it did not reach.
BOOST_FIXTURE_TEST_CASE( ACanceledRunAfterARulesChangeLeavesTheMarkersAndOverlayAsTheyWere, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/pic_programmer/pic_programmer", true );
    startWorker();

    requestWholeBoard();
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );
    publishWaiting();
    BOOST_REQUIRE( !m_board->Markers().empty() );

    DRC_VIOLATION_OVERLAY overlay;

    auto refreshOverlay = [&]()
    {
        overlay.Refresh( m_board.get(), true, EDA_UNITS::MM, KIGFX::COLOR4D( 1.0, 0.0, 0.0, 1.0 ),
                         KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 ) );
    };

    bool isCanceled = false;

    for( int attempt = 0; attempt < 20 && !isCanceled; ++attempt )
    {
        // A rules change, which makes many more violations or many fewer, so that the run has a great deal to find.
        // The board's engine reads the rules again, which is what takes the old markers' rule pointers: the board
        // before the run is the board after that, and only publishing a result changes it from there.
        changeClearance( pcbIUScale.mmToIU( attempt % 2 == 0 ? 0.3 : -0.3 ) );

        refreshOverlay();

        const std::multiset<std::string> markersBefore = markersOnBoard();
        const std::unordered_set<KIID>   violatorsBefore = overlay.Violators();
        const std::unordered_set<KIID>   shownBefore = overlay.ShownIds();

        waitForRunAt( 0.0, std::chrono::seconds( 30 ) );

        if( m_worker->GetState().m_isRunning )
            m_worker->Cancel();

        BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );

        bool isEveryResultIncomplete = true;
        int  incompleteCount = 0;

        while( std::unique_ptr<DRC_ONLINE_WORKER_RESULT> result = m_worker->TakeResult() )
        {
            BOOST_CHECK( !result->m_error );
            isEveryResultIncomplete = isEveryResultIncomplete && result->m_isIncomplete;
            incompleteCount += result->m_isIncomplete ? 1 : 0;

            DRC_ONLINE_RESULT published = m_worker->Publish( *m_board, &engine(), *result );
            DRC_ONLINE_CHECK::ApplyToBoard( m_board.get(), published );
        }

        // The run finished before the cancel got to it: a complete result replaced the markers; try again
        if( !isEveryResultIncomplete || incompleteCount == 0 )
            continue;

        isCanceled = true;
        refreshOverlay();

        BOOST_CHECK( markersOnBoard() == markersBefore );
        BOOST_CHECK( overlay.Violators() == violatorsBefore );
        BOOST_CHECK( overlay.ShownIds() == shownBefore );
    }

    BOOST_CHECK( isCanceled );
}


// Destroying the worker in the middle of a whole-board run on the largest demo returns within the cancel latency of
// a run plus what destroying an idle worker costs (freeing the copy of the board, on the worker's thread, before the
// join returns): the run in flight does not hold the interface thread up.  The two are sampled in alternating pairs
// of workers made alike, and compared by the least of each (freeing the copy is noisy, and the noise only adds).
BOOST_FIXTURE_TEST_CASE( DestroyingTheWorkerMidRunReturnsWithinTheCancelLatency, ONLINE_WORKER_FIXTURE )
{
    load( "../../../demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard", false );

    const int samples = isSanitized() ? 3 : 8;

    auto waitWhile = [&]( auto aCondition, std::chrono::milliseconds aTimeout )
    {
        CLOCK::time_point start = CLOCK::now();

        while( aCondition() && CLOCK::now() - start < aTimeout )
            std::this_thread::sleep_for( std::chrono::microseconds( 200 ) );
    };

    auto isRunning = [&]()
    {
        return m_worker->GetState().m_isRunning;
    };

    auto isNotRunning = [&]()
    {
        return !m_worker->GetState().m_isRunning;
    };

    // How long a whole-board run takes, uncancelled, and how far its progress gets
    startWorker();
    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 10 ) ) );
    requestWholeBoard();
    waitWhile( isNotRunning, std::chrono::minutes( 5 ) );

    CLOCK::time_point runStart = CLOCK::now();
    double            highestFraction = 0.0;

    while( isRunning() )
    {
        highestFraction = std::max( highestFraction, m_worker->GetState().m_fraction );
        std::this_thread::sleep_for( std::chrono::microseconds( 200 ) );
    }

    const double runMs = msSince( runStart );

    BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );
    BOOST_REQUIRE( m_worker->TakeResult() );

    std::vector<double> cancelMs;
    std::vector<double> destroyMs;
    std::vector<double> earlyDestroyMs;
    std::vector<double> idleDestroyMs;

    auto pointOf = [&]( int aSample )
    {
        return std::chrono::microseconds( static_cast<long long>( runMs * 1000.0 * ( aSample + 0.5 ) / samples ) );
    };

    // The person's cancel at points spread over the run: from Cancel() to the run's end.  A cancel counts only if the
    // run was still going when it was made: on a loaded machine a run can finish before the point comes (#1043).  So
    // runs are made until there are enough samples, up to a limit, and each round after the first waits half as long
    // as the one before, so the points come early enough for a slow run.
    for( int ii = 0; ii < 4 * samples && static_cast<int>( cancelMs.size() ) < samples; ++ii )
    {
        requestWholeBoard();
        waitWhile( isNotRunning, std::chrono::minutes( 5 ) );
        std::this_thread::sleep_for( pointOf( ii % samples ) / ( 1 << ( ii / samples ) ) );

        if( isRunning() )
        {
            CLOCK::time_point start = CLOCK::now();
            m_worker->Cancel();
            waitWhile( isRunning, std::chrono::minutes( 5 ) );
            cancelMs.push_back( msSince( start ) );
        }

        BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 5 ) ) );
        m_worker->TakeResult();
    }

    // The cancel loop's worker has run many times and its heap is shaped by that: it is let go and is not a sample of
    // the baseline, whose workers are all made fresh and have run once, as each mid-run one has
    m_worker.reset();

    // Destroying a worker at a point of a run, and destroying an idle one that has run once, in pairs with the order
    // alternating: freeing the copy is most of either cost, it varies from one machine's allocator to another's (a
    // tenth of a second on one, half a second on another), and so does the drift of either through the test
    auto destroyIdle = [&]()
    {
        startWorker();
        requestWholeBoard();
        BOOST_REQUIRE( m_worker->WaitUntilSettled( std::chrono::minutes( 10 ) ) );

        CLOCK::time_point start = CLOCK::now();
        m_worker.reset();
        idleDestroyMs.push_back( msSince( start ) );
    };

    auto destroyMidRun = [&]( int aSample )
    {
        startWorker();
        requestWholeBoard();
        waitWhile( isNotRunning, std::chrono::minutes( 10 ) );
        std::this_thread::sleep_for( pointOf( aSample ) );

        bool wasRunning = isRunning();

        CLOCK::time_point start = CLOCK::now();
        m_worker.reset();

        if( wasRunning )
        {
            destroyMs.push_back( msSince( start ) );

            if( aSample < samples / 2 )
                earlyDestroyMs.push_back( destroyMs.back() );
        }
    };

    // A destroy counts as mid-run only if the run was still going when it was made (a run that finished first is not
    // a sample of what is tested, and on a loaded machine it happens), so pairs are made until there are enough
    // of them, up to a limit; the ones made in the first half of the run are what is judged
    for( int ii = 0; ii < 4 * samples
                     && ( static_cast<int>( destroyMs.size() ) < samples
                          || static_cast<int>( earlyDestroyMs.size() ) < samples / 2 );
         ++ii )
    {
        if( ii % 2 == 0 )
        {
            destroyIdle();
            destroyMidRun( ii % samples );
        }
        else
        {
            destroyMidRun( ii % samples );
            destroyIdle();
        }
    }

    BOOST_REQUIRE( !cancelMs.empty() );
    BOOST_REQUIRE( !destroyMs.empty() );
    BOOST_REQUIRE( !earlyDestroyMs.empty() );

    auto describe = []( std::vector<double> aValues )
    {
        std::sort( aValues.begin(), aValues.end() );
        return "median " + std::to_string( aValues[aValues.size() / 2] ) + " ms, " + std::to_string( aValues.front() )
               + " to " + std::to_string( aValues.back() ) + " ms, n=" + std::to_string( aValues.size() );
    };

    BOOST_TEST_MESSAGE( "a whole-board run takes " << runMs << " ms; its progress reached " << highestFraction );
    BOOST_TEST_MESSAGE( "cancel to the end of the run: " << describe( cancelMs ) );
    BOOST_TEST_MESSAGE( "destroying an idle worker: " << describe( idleDestroyMs ) );
    BOOST_TEST_MESSAGE( "destroying the worker mid-run: " << describe( destroyMs ) );

    // What a destroy costs with nothing in its way is the cost of freeing the copy, and anything else a sample holds
    // (other jobs on the machine, the allocator returning memory to the system, the run's threads on the same cores)
    // only adds to that, by 100 ms and more from one sample to the next.  A median of eight is a draw from that
    // noise, and the medians of two sets of eight differ by it: #689 saw 120 ms on a Linux CI machine, with the worst
    // cancel under 8 ms, though a worker destroyed mid-run and one destroyed idle free the same copy (3 ms apart in
    // the median over 30 runs on a Linux development machine).  So the mid-run side is its least, the cost with the
    // least in the way, and the idle side is its median: least against least let the idle set's one luckiest free set
    // the bar, and failed 1 run in 30 under a parallel build on Windows, an idle least of 320 ms against a median of
    // 530 (#918).  The mid-run set is the destroys made in the first half of the run: a destroy that waited for the
    // run would add its remainder to each, and the least of those is over half a run (600 ms there, seconds under
    // load), where over the whole run the least is the destroy nearest the end, which waits for almost nothing.
    std::vector<double> idleSorted = idleDestroyMs;
    std::sort( idleSorted.begin(), idleSorted.end() );

    double worstCancel = *std::max_element( cancelMs.begin(), cancelMs.end() );
    double idle = idleSorted[idleSorted.size() / 2];
    double midRun = *std::min_element( earlyDestroyMs.begin(), earlyDestroyMs.end() );
    double allowance = 100.0;

    BOOST_TEST_MESSAGE( "compared: least of " << earlyDestroyMs.size() << " early mid-run " << midRun
                                              << " ms, against a bound of " << idle + 2.0 * worstCancel + allowance
                                              << " ms (margin " << idle + 2.0 * worstCancel + allowance - midRun
                                              << " ms)" );

    // Under a sanitizer, freeing the copy takes a second or more and varies more than a cancel takes: there the
    // figures are reported and not judged
    if( isSanitized() )
        return;

    // The figures go into the failure itself, since CI does not print the messages above: a failure has to carry what
    // it takes to tell a destroy that waited for the run from a machine that freed slowly (#918)
    BOOST_CHECK_MESSAGE( midRun <= idle + 2.0 * worstCancel + allowance,
                         "destroying mid-run took " << midRun << " ms (least of " << earlyDestroyMs.size()
                                                    << " in the first half of the run) against " << idle
                                                    << " ms for an idle worker (median of " << idleDestroyMs.size()
                                                    << ") and a worst cancel of " << worstCancel << " ms; a run takes "
                                                    << runMs << " ms; cancel: " << describe( cancelMs )
                                                    << "; idle: " << describe( idleDestroyMs ) << "; mid-run, first "
                                                    << "half: " << describe( earlyDestroyMs )
                                                    << "; mid-run, all: " << describe( destroyMs ) );
}


BOOST_AUTO_TEST_SUITE_END()

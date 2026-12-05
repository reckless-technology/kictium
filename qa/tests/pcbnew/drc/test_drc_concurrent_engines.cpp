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


/**
 * Two engines can run at the same time. Each engine owns its provider instances, so a batch run on one
 * board and a scoped run on another, in two threads, report what they report one after the other. Run
 * under ThreadSanitizer this also shows that nothing else the runs share is written.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcbnew_utils/board_test_utils.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_test_provider.h>
#include <thread_pool.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>


namespace
{

/// One violation as text: the code, its items, the layer, the place and the message
using VIOLATION_TEXTS = std::vector<std::string>;


DRC_ENGINE& engineOf( BOARD& aBoard )
{
    return *aBoard.GetDesignSettings().m_DRCEngine;
}


/// Run @p aRun on @p aBoard's engine and collect what it reports, in a fixed order
VIOLATION_TEXTS record( BOARD& aBoard, const std::function<void()>& aRun )
{
    VIOLATION_TEXTS texts;

    engineOf( aBoard ).SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                 const std::function<void( PCB_MARKER* )>& )
            {
                std::string text = std::to_string( aItem->GetErrorCode() );

                for( const KIID& id : aItem->GetIDs() )
                    text += " " + id.AsStdString();

                text += " layer " + std::to_string( aLayer ) + " at " + std::to_string( aPosition.x ) + ","
                        + std::to_string( aPosition.y ) + " " + aItem->GetErrorMessage( false ).ToStdString();
                texts.push_back( text );
            } );

    aRun();
    engineOf( aBoard ).ClearViolationHandler();

    std::sort( texts.begin(), texts.end() );
    return texts;
}


VIOLATION_TEXTS runBatch( BOARD& aBoard )
{
    return record( aBoard,
                   [&]()
                   {
                       engineOf( aBoard ).RunTests( EDA_UNITS::MM, true, false );
                   } );
}


VIOLATION_TEXTS runScoped( BOARD& aBoard, const std::vector<BOARD_ITEM*>& aScope )
{
    aBoard.IncrementTimeStamp();

    return record( aBoard,
                   [&]()
                   {
                       engineOf( aBoard ).RunScopedTests( EDA_UNITS::MM, aScope, true );
                   } );
}


/// Every second track and every second footprint: a scope big enough to have violations in it
std::vector<BOARD_ITEM*> scopeOf( BOARD& aBoard )
{
    std::vector<BOARD_ITEM*> scope;
    size_t                   index = 0;

    for( PCB_TRACK* track : aBoard.Tracks() )
    {
        if( index++ % 2 == 0 )
            scope.push_back( track );
    }

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( index++ % 2 == 0 )
            scope.push_back( footprint );
    }

    return scope;
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRCConcurrentEngines )


// Each engine has its own provider instances, made when it starts
BOOST_AUTO_TEST_CASE( EnginesOwnTheirProviders )
{
    // A manager per board: loading a second project into one manager unloads the first, and the
    // first board would keep a pointer to the freed project
    SETTINGS_MANAGER       firstSettingsManager;
    SETTINGS_MANAGER       secondSettingsManager;
    std::unique_ptr<BOARD> first;
    std::unique_ptr<BOARD> second;

    KI_TEST::LoadBoard( firstSettingsManager, "../../../demos/pic_programmer/pic_programmer", first );
    KI_TEST::LoadBoard( secondSettingsManager, "../../../demos/stickhub/StickHub", second );

    std::vector<DRC_TEST_PROVIDER*> firstProviders = engineOf( *first ).GetTestProviders();
    std::vector<DRC_TEST_PROVIDER*> secondProviders = engineOf( *second ).GetTestProviders();

    BOOST_REQUIRE( !firstProviders.empty() );
    BOOST_REQUIRE_EQUAL( firstProviders.size(), secondProviders.size() );

    for( size_t ii = 0; ii < firstProviders.size(); ++ii )
    {
        BOOST_CHECK( firstProviders[ii] != secondProviders[ii] );
        BOOST_CHECK( firstProviders[ii]->GetName() == secondProviders[ii]->GetName() );
    }
}


// A batch run on one board and a scoped run on another, at the same time, equal the same two runs
// one after the other.
BOOST_AUTO_TEST_CASE( BatchAndScopedRunsAtOnceEqualOneAfterTheOther )
{
    // A manager per board, as above
    SETTINGS_MANAGER       batchSettingsManager;
    SETTINGS_MANAGER       scopedSettingsManager;
    std::unique_ptr<BOARD> batchBoard;
    std::unique_ptr<BOARD> scopedBoard;

    KI_TEST::LoadBoard( batchSettingsManager, "../../../demos/stickhub/StickHub", batchBoard );
    KI_TEST::LoadBoard( scopedSettingsManager, "../../../demos/pic_programmer/pic_programmer", scopedBoard );

    // No cap, so that neither run stops counting at a limit the other has not reached
    engineOf( *batchBoard ).SetViolationLimit( 10000000 );
    engineOf( *scopedBoard ).SetViolationLimit( 10000000 );

    // Move things at random so that the board has violations of the kinds a scoped run reports
    std::mt19937                       random( 340 );
    std::uniform_int_distribution<int> offset( pcbIUScale.mmToIU( -1.0 ), pcbIUScale.mmToIU( 1.0 ) );

    for( FOOTPRINT* footprint : scopedBoard->Footprints() )
        footprint->Move( VECTOR2I( offset( random ), offset( random ) ) );

    for( PCB_TRACK* track : scopedBoard->Tracks() )
        track->Move( VECTOR2I( offset( random ), offset( random ) ) );

    std::vector<BOARD_ITEM*> scope = scopeOf( *scopedBoard );
    BOOST_REQUIRE( !scope.empty() );

    VIOLATION_TEXTS batchAlone = runBatch( *batchBoard );
    VIOLATION_TEXTS scopedAlone = runScoped( *scopedBoard, scope );

    BOOST_TEST_MESSAGE( "alone: " << batchAlone.size() << " batch violations, " << scopedAlone.size()
                                  << " scoped violations" );
    BOOST_REQUIRE( !batchAlone.empty() );
    BOOST_REQUIRE( !scopedAlone.empty() );

    constexpr int ROUNDS = 3;

    for( int round = 0; round < ROUNDS; ++round )
    {
        VIOLATION_TEXTS batchTogether;
        VIOLATION_TEXTS scopedTogether;
        std::atomic_int started{ 0 };

        auto meet = [&]()
        {
            ++started;

            while( started.load() < 2 )
                std::this_thread::yield();
        };

        std::thread batchThread(
                [&]()
                {
                    meet();
                    batchTogether = runBatch( *batchBoard );
                } );

        std::thread scopedThread(
                [&]()
                {
                    meet();
                    scopedTogether = runScoped( *scopedBoard, scope );
                } );

        batchThread.join();
        scopedThread.join();

        BOOST_CHECK_MESSAGE( batchTogether == batchAlone, "round " << round << ": the batch run reported "
                                                                   << batchTogether.size() << " violations beside a "
                                                                   << "scoped run, " << batchAlone.size() << " alone" );
        BOOST_CHECK_MESSAGE( scopedTogether == scopedAlone,
                             "round " << round << ": the scoped run reported " << scopedTogether.size()
                                      << " violations beside a batch run, " << scopedAlone.size() << " alone" );
    }
}


BOOST_AUTO_TEST_CASE( PoolPriorityIsPerEngineAndChangesNoResult )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "../../../demos/stickhub/StickHub", board );
    engineOf( *board ).SetViolationLimit( 10000000 );

    // Engines start at the pool's default priority, and each keeps its own
    BOOST_CHECK_EQUAL( static_cast<int>( engineOf( *board ).GetPoolPriority() ), 0 );

    DRC_ENGINE other( board.get(), &board->GetDesignSettings() );
    other.SetPoolPriority( BS::pr::low );
    BOOST_CHECK_EQUAL( static_cast<int>( other.GetPoolPriority() ), static_cast<int>( BS::pr::low ) );
    BOOST_CHECK_EQUAL( static_cast<int>( engineOf( *board ).GetPoolPriority() ), 0 );

    // A run at low priority reports what a run at the default does: the priority orders tasks, nothing else
    VIOLATION_TEXTS normal = runBatch( *board );
    BOOST_REQUIRE( !normal.empty() );

    engineOf( *board ).SetPoolPriority( BS::pr::low );
    VIOLATION_TEXTS low = runBatch( *board );

    engineOf( *board ).SetPoolPriority( BS::pr::high );
    VIOLATION_TEXTS high = runBatch( *board );

    BOOST_CHECK( low == normal );
    BOOST_CHECK( high == normal );
}


BOOST_AUTO_TEST_SUITE_END()

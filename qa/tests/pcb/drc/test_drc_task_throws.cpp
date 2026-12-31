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
 * A task of the design rule check which throws fails the run: the pool keeps what a task threw in its future, and a
 * check which only waited for the future lost it, or, counting the tasks which ended normally, never ended (#1205).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_task_wait.h>
#include <footprint.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <reporter.h>
#include <thread_pool.h>
#include <zone.h>


namespace
{

/// Makes a task of every wait of one provider throw: the engine's log says which provider it is about to run
class FAULTY_PROVIDER : public REPORTER
{
public:
    FAULTY_PROVIDER( DRC_ENGINE& aEngine, const wxString& aProvider ) :
            m_engine( aEngine ),
            m_startLine( wxString::Format( wxS( "Run DRC provider: '%s'" ), aProvider ) )
    {
        m_engine.SetLogReporter( this );
    }

    ~FAULTY_PROVIDER() override
    {
        g_drcTaskProbeForTests = nullptr;
        m_engine.SetLogReporter( nullptr );
    }

    REPORTER& Report( const wxString& aText, SEVERITY aSeverity = RPT_SEVERITY_UNDEFINED ) override
    {
        if( aText == m_startLine )
        {
            m_wasRun = true;
            g_drcTaskProbeForTests = []()
            {
                throw std::runtime_error( "thrown on purpose" );
            };
        }
        else if( aText.StartsWith( wxS( "Run DRC provider: " ) ) )
        {
            g_drcTaskProbeForTests = nullptr;
        }

        return REPORTER::Report( aText, aSeverity );
    }

    bool WasRun() const { return m_wasRun; }

private:
    DRC_ENGINE& m_engine;
    wxString    m_startLine;
    bool        m_wasRun = false;
};


/// Two pads of different nets nearer than their clearance, a track between two others, and an edge close to them
std::unique_ptr<BOARD> makeBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 2 );

    NETINFO_ITEM* netA = new NETINFO_ITEM( board.get(), wxS( "A" ), 1 );
    NETINFO_ITEM* netB = new NETINFO_ITEM( board.get(), wxS( "B" ), 2 );
    board->Add( netA );
    board->Add( netB );

    FOOTPRINT* footprint = new FOOTPRINT( board.get() );
    board->Add( footprint );

    for( int ii = 0; ii < 2; ++ii )
    {
        PAD* pad = new PAD( footprint );
        pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 0.4 ), pcbIUScale.mmToIU( 0.4 ) ) );
        pad->SetLayerSet( LSET( { F_Cu } ) );
        pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 0.7 * ii ), 0 ) );
        pad->SetNet( ii == 0 ? netA : netB );
        footprint->Add( pad );

        PCB_TRACK* track = new PCB_TRACK( board.get() );
        track->SetStart( VECTOR2I( 0, pcbIUScale.mmToIU( 1.0 + 0.3 * ii ) ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5.0 ), pcbIUScale.mmToIU( 1.0 + 0.3 * ii ) ) );
        track->SetWidth( pcbIUScale.mmToIU( 0.2 ) );
        track->SetLayer( F_Cu );
        track->SetNet( ii == 0 ? netA : netB );
        board->Add( track );
    }

    PCB_SHAPE* edge = new PCB_SHAPE( board.get(), SHAPE_T::RECTANGLE );
    edge->SetLayer( Edge_Cuts );
    edge->SetStart( VECTOR2I( pcbIUScale.mmToIU( -0.3 ), pcbIUScale.mmToIU( -0.3 ) ) );
    edge->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 6.0 ), pcbIUScale.mmToIU( 3.0 ) ) );
    board->Add( edge );

    ZONE* zone = new ZONE( board.get() );
    zone->SetLayer( B_Cu );
    zone->SetNet( netA );
    zone->Outline()->NewOutline();
    zone->Outline()->Append( 0, 0 );
    zone->Outline()->Append( pcbIUScale.mmToIU( 2.0 ), 0 );
    zone->Outline()->Append( pcbIUScale.mmToIU( 2.0 ), pcbIUScale.mmToIU( 2.0 ) );
    board->Add( zone );

    BOARD_DESIGN_SETTINGS& settings = board->GetDesignSettings();
    settings.m_MinClearance = pcbIUScale.mmToIU( 0.5 );
    settings.m_CopperEdgeClearance = pcbIUScale.mmToIU( 0.5 );
    settings.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( 0.5 ) );

    if( !settings.m_DRCEngine )
        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( board.get(), &settings );

    settings.m_DRCEngine->InitEngine( wxFileName() );

    return board;
}


/// What one run reports, in the order it reports it
std::vector<std::string> runOnce( DRC_ENGINE& aEngine )
{
    std::vector<std::string> reported;

    aEngine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                 const std::function<void( PCB_MARKER* )>& )
            {
                reported.push_back( std::to_string( aItem->GetErrorCode() ) + " layer " + std::to_string( aLayer )
                                    + " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y ) );
            } );

    aEngine.RunTests( EDA_UNITS::MM, true, false );
    aEngine.ClearViolationHandler();
    return reported;
}


/// What a run over every track reports, sorted: a scoped run is the online check's
std::vector<std::string> runScopedOnce( BOARD& aBoard, DRC_ENGINE& aEngine )
{
    std::vector<std::string> reported;

    aEngine.SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>& aItem, const VECTOR2I& aPosition, int aLayer,
                 const std::function<void( PCB_MARKER* )>& )
            {
                reported.push_back( std::to_string( aItem->GetErrorCode() ) + " layer " + std::to_string( aLayer )
                                    + " at " + std::to_string( aPosition.x ) + "," + std::to_string( aPosition.y ) );
            } );

    std::vector<BOARD_ITEM*> items( aBoard.Tracks().begin(), aBoard.Tracks().end() );
    aEngine.RunScopedTests( EDA_UNITS::MM, items, true );
    aEngine.ClearViolationHandler();
    std::sort( reported.begin(), reported.end() );
    return reported;
}


void armThrowingProbe()
{
    g_drcTaskProbeForTests = []()
    {
        throw std::runtime_error( "thrown on purpose" );
    };
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRCTaskThrows )


// The wait returns, with the exception, only once every task has ended: they hold the caller's locals
BOOST_AUTO_TEST_CASE( AThrowingTaskIsRethrownAfterEveryTaskHasEnded )
{
    std::atomic<int> ended( 0 );
    auto             tasks = GetKiCadThreadPool().submit_loop(
            0, 64,
            [&]( int aIndex )
            {
                if( aIndex == 0 )
                    throw std::runtime_error( "thrown on purpose" );

                std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
                ++ended;
            },
            64 );

    int reports = 0;

    BOOST_CHECK_THROW( WaitForDrcTasks( tasks,
                                        [&]()
                                        {
                                            ++reports;
                                        } ),
                       std::runtime_error );
    BOOST_CHECK_EQUAL( ended.load(), 63 );
    BOOST_CHECK_GE( reports, 1 );
}


// A run which failed is told from one which did not by its message, so there is one whatever was thrown
BOOST_AUTO_TEST_CASE( EveryFailureHasAMessage )
{
    BOOST_CHECK_EQUAL( DRC_ENGINE::DescribeFailure( std::make_exception_ptr( std::runtime_error( "full" ) ) ),
                       wxString( wxS( "full" ) ) );
    BOOST_CHECK( !DRC_ENGINE::DescribeFailure( std::make_exception_ptr( std::runtime_error( "" ) ) ).empty() );
    BOOST_CHECK( !DRC_ENGINE::DescribeFailure( std::make_exception_ptr( std::runtime_error( "\xE9t\xE9" ) ) ).empty() );
    BOOST_CHECK( !DRC_ENGINE::DescribeFailure( std::make_exception_ptr( 42 ) ).empty() );
}


// The two providers which hung: the run ends with what the task threw, and the next run is a whole one again
BOOST_AUTO_TEST_CASE( AClearanceTaskWhichThrowsFailsTheRun )
{
    std::unique_ptr<BOARD>         board = makeBoard();
    DRC_ENGINE&                    engine = *board->GetDesignSettings().m_DRCEngine;
    const std::vector<std::string> clean = runOnce( engine );

    BOOST_REQUIRE( !clean.empty() );

    for( const wxString& provider : { wxS( "clearance" ), wxS( "edge_clearance" ) } )
    {
        BOOST_TEST_CONTEXT( provider.ToStdString() )
        {
            {
                FAULTY_PROVIDER faulty( engine, provider );

                BOOST_CHECK_THROW( runOnce( engine ), std::runtime_error );
                BOOST_CHECK( faulty.WasRun() );
            }

            engine.ClearViolationHandler();

            const std::vector<std::string> after = runOnce( engine );
            BOOST_CHECK_EQUAL_COLLECTIONS( after.begin(), after.end(), clean.begin(), clean.end() );
        }
    }
}


// The zone caches are built before any provider runs, and their wait rethrows too.  The engine which failed there
// then finds what a fresh one does, in a whole run and in a scoped one.
BOOST_AUTO_TEST_CASE( ACacheTaskWhichThrowsLeavesTheEngineClean )
{
    std::unique_ptr<BOARD> board = makeBoard();
    DRC_ENGINE&            engine = *board->GetDesignSettings().m_DRCEngine;

    // What a fresh engine finds, on the same board: which of two tracks carries their marker goes by their UUIDs
    DRC_ENGINE fresh( board.get(), &board->GetDesignSettings() );
    fresh.InitEngine( wxFileName() );

    const std::vector<std::string> clean = runOnce( fresh );
    const std::vector<std::string> scopedClean = runScopedOnce( *board, fresh );
    BOOST_REQUIRE( !clean.empty() );
    BOOST_REQUIRE( !scopedClean.empty() );

    {
        // No provider has this name: the first provider to start would disarm the probe, and nothing would throw
        FAULTY_PROVIDER faulty( engine, wxS( "none" ) );

        armThrowingProbe();
        BOOST_CHECK_THROW( runOnce( engine ), std::runtime_error );
        engine.ClearViolationHandler();

        armThrowingProbe();
        BOOST_CHECK_THROW( runScopedOnce( *board, engine ), std::runtime_error );
        engine.ClearViolationHandler();
    }

    const std::vector<std::string> scopedAfter = runScopedOnce( *board, engine );
    BOOST_CHECK_EQUAL_COLLECTIONS( scopedAfter.begin(), scopedAfter.end(), scopedClean.begin(), scopedClean.end() );

    const std::vector<std::string> after = runOnce( engine );
    BOOST_CHECK_EQUAL_COLLECTIONS( after.begin(), after.end(), clean.begin(), clean.end() );
}


BOOST_AUTO_TEST_SUITE_END()

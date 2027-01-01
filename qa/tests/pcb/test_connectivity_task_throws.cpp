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
 * A task of the connectivity code which throws is heard of: the pool keeps what a task threw in its future, and code
 * which only waited for the future went on with connections which were incomplete (#1210).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <atomic>
#include <memory>
#include <stdexcept>

#include <board.h>
#include <board_commit.h>
#include <connectivity/connectivity_data.h>
#include <connectivity/connectivity_task_wait.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <zone.h>
#include <pcb_utils/board_test_utils.h>
#include <tool/tool_manager.h>

#include <wx/log.h>


namespace
{

/// Two pads of one net, 5 mm apart, and no track between them yet
std::unique_ptr<BOARD> makeBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    NETINFO_ITEM*          net = new NETINFO_ITEM( board.get(), wxS( "A" ), 1 );
    board->Add( net );

    FOOTPRINT* footprint = new FOOTPRINT( board.get() );
    board->Add( footprint );

    for( int ii = 0; ii < 2; ++ii )
    {
        PAD* pad = new PAD( footprint );
        pad->SetPadstackMode( PADSTACK::MODE::NORMAL );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 0.5 ), pcbIUScale.mmToIU( 0.5 ) ) );
        pad->SetLayerSet( LSET( { F_Cu } ) );
        pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 5.0 * ii ), 0 ) );
        pad->SetNet( net );
        footprint->Add( pad );
    }

    return board;
}


PCB_TRACK* makeTrack( BOARD& aBoard )
{
    PCB_TRACK* track = new PCB_TRACK( &aBoard );
    track->SetStart( VECTOR2I( 0, 0 ) );
    track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5.0 ), 0 ) );
    track->SetWidth( pcbIUScale.mmToIU( 0.2 ) );
    track->SetLayer( F_Cu );
    track->SetNet( aBoard.FindNet( 1 ) );
    return track;
}


/// Makes one task of every wait throw for as long as it lives
struct THROWING_TASKS
{
    THROWING_TASKS()
    {
        g_connectivityTaskProbeForTests = []()
        {
            throw std::runtime_error( "thrown on purpose" );
        };
    }

    ~THROWING_TASKS() { g_connectivityTaskProbeForTests = nullptr; }
};


/// Fails the index of the first zone island asked for, for as long as it lives
struct THROWING_ISLAND
{
    THROWING_ISLAND()
    {
        g_connectivityIslandProbeForTests = [this]()
        {
            if( !m_hasThrown.exchange( true ) )
                throw std::runtime_error( "thrown on purpose" );
        };
    }

    ~THROWING_ISLAND() { g_connectivityIslandProbeForTests = nullptr; }

    std::atomic<bool> m_hasThrown = false;
};


/// A filled zone of two square islands on net B, away from the pads
ZONE* makeZone( BOARD& aBoard )
{
    NETINFO_ITEM* net = new NETINFO_ITEM( &aBoard, wxS( "B" ), 2 );
    aBoard.Add( net );

    SHAPE_POLY_SET fill;

    for( int x : { 20, 30 } )
    {
        fill.NewOutline();

        for( const auto& [dx, dy] : { std::pair( 0, 0 ), std::pair( 5, 0 ), std::pair( 5, 5 ), std::pair( 0, 5 ) } )
            fill.Append( pcbIUScale.mmToIU( x + dx ), pcbIUScale.mmToIU( 20 + dy ) );
    }

    ZONE* zone = new ZONE( &aBoard );
    zone->SetLayer( F_Cu );
    zone->SetNet( net );
    *zone->Outline() = fill;
    zone->SetFilledPolysList( F_Cu, fill );
    zone->SetIsFilled( true );
    return zone;
}


/// Keeps what is logged for as long as it lives
struct LOG_CAPTURE : public wxLog
{
    LOG_CAPTURE() { m_previous = wxLog::SetActiveTarget( this ); }

    ~LOG_CAPTURE() override { wxLog::SetActiveTarget( m_previous ); }

    void DoLogTextAtLevel( wxLogLevel aLevel, const wxString& aMessage ) override
    {
        if( aLevel == wxLOG_Error )
            m_errors += aMessage;
    }

    wxString m_errors;
    wxLog*   m_previous = nullptr;
};

} // namespace


BOOST_AUTO_TEST_SUITE( ConnectivityTaskThrows )


BOOST_AUTO_TEST_CASE( ABuildWhoseTaskThrowsFails )
{
    std::unique_ptr<BOARD> board = makeBoard();
    board->Add( makeTrack( *board ) );

    {
        THROWING_TASKS throwing;
        BOOST_CHECK_THROW( board->BuildConnectivity(), std::runtime_error );
    }

    BOOST_REQUIRE( board->BuildConnectivity() );
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 0 );
}


// What was not searched is searched at the next recalculation, not taken for done
BOOST_AUTO_TEST_CASE( ASearchWhichThrowsIsDoneAgain )
{
    std::unique_ptr<BOARD> board = makeBoard();
    BOOST_REQUIRE( board->BuildConnectivity() );
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 1 );

    board->Add( makeTrack( *board ) );

    {
        THROWING_TASKS throwing;
        BOOST_CHECK_THROW( board->GetConnectivity()->RecalculateRatsnest(), std::runtime_error );
    }

    board->GetConnectivity()->RecalculateRatsnest();
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 0 );
}


// One island which cannot be indexed costs that island, not the connections of the rest of the board
BOOST_AUTO_TEST_CASE( AFailedZoneIslandLosesNothingElse )
{
    std::unique_ptr<BOARD> board = makeBoard();
    PCB_TRACK*             track = makeTrack( *board );
    board->Add( track );
    board->Add( makeZone( *board ) );

    // A third pad of the pads' net, reached by nothing
    PAD* lone = new PAD( board->GetFirstFootprint() );
    lone->SetPadstackMode( PADSTACK::MODE::NORMAL );
    lone->SetAttribute( PAD_ATTRIB::SMD );
    lone->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    lone->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 0.5 ), pcbIUScale.mmToIU( 0.5 ) ) );
    lone->SetLayerSet( LSET( { F_Cu } ) );
    lone->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10.0 ), 0 ) );
    lone->SetNet( board->FindNet( 1 ) );
    board->GetFirstFootprint()->Add( lone );

    {
        THROWING_ISLAND throwing;
        BOOST_CHECK_THROW( board->BuildConnectivity(), std::runtime_error );
    }

    // The track and the two pads it joins
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetConnectedItems( track, EXCLUDE_ZONES ).size(), 3 );
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 1 );

    // The next build tries the island again
    BOOST_REQUIRE( board->BuildConnectivity() );
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 1 );
}


// The edit is made by the time the ratsnest is recalculated, so the commit completes
BOOST_AUTO_TEST_CASE( ACommitWhoseTaskThrowsCompletes )
{
    std::unique_ptr<BOARD> board = makeBoard();
    BOOST_REQUIRE( board->BuildConnectivity() );

    TOOL_MANAGER toolMgr;
    toolMgr.SetEnvironment( board.get(), nullptr, nullptr, nullptr, nullptr );
    KI_TEST::DUMMY_TOOL* tool = new KI_TEST::DUMMY_TOOL();
    toolMgr.RegisterTool( tool );

    BOARD_COMMIT commit( &toolMgr, true, false );
    commit.Add( makeTrack( *board ) );

    {
        LOG_CAPTURE    log; // there is no editor to tell, so it is logged
        THROWING_TASKS throwing;
        BOOST_CHECK_NO_THROW( commit.Push( wxS( "Add track" ), SKIP_UNDO | SKIP_SET_DIRTY ) );
        log.Flush();
        BOOST_CHECK_MESSAGE( log.m_errors.Contains( wxS( "thrown on purpose" ) ),
                             "the failure was not reported: " << log.m_errors );
    }

    BOOST_CHECK_EQUAL( board->Tracks().size(), 1 );
    board->GetConnectivity()->RecalculateRatsnest();
    BOOST_CHECK_EQUAL( board->GetConnectivity()->GetUnconnectedCount( false ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()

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
 * @file test_pns_conflict_mode.cpp
 *
 * Shift+R's four conflict modes (#515, R1 of docs/reckless/interactive-routing.md): the cycle steps through Ignore,
 * Walk around, Shove and Stop and round again, the settings stored are each mode's, and a route in hand is laid again
 * on each press for the cursor where it is.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <vector>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>

#include <router/pns_conflict_mode.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The routing settings as each conflict mode stores them: the router mode, and whether violations are allowed
struct STORED
{
    PNS::PNS_MODE mode;
    bool          areViolationsAllowed;
};


STORED storedOf( const PNS::ROUTING_SETTINGS& aSettings )
{
    return { aSettings.Mode(), aSettings.GetAllowDRCViolationsSetting() };
}


/// A pad of net SIG to route from, and a track of net OTHER across the way the route goes
struct CONFLICT_MODE_FIXTURE
{
    CONFLICT_MODE_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( net );
        NETINFO_ITEM* other = new NETINFO_ITEM( &m_board, wxT( "OTHER" ), 2 );
        m_board.Add( other );

        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        m_board.Add( footprint );

        m_pad = new PAD( footprint );
        m_pad->SetAttribute( PAD_ATTRIB::SMD );
        m_pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        m_pad->SetSize( F_Cu, VECTOR2I( mm( 2 ), mm( 2 ) ) );
        m_pad->SetLayerSet( PAD::SMDMask() );
        m_pad->SetNet( net );
        m_pad->SetPosition( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        footprint->Add( m_pad );

        PCB_TRACK* track = new PCB_TRACK( &m_board );
        track->SetStart( VECTOR2I( mm( 20 ), mm( 6 ) ) );
        track->SetEnd( VECTOR2I( mm( 20 ), mm( 14 ) ) );
        track->SetWidth( mm( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( other );
        m_board.Add( track );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
    }

    /// Start a route from the pad in @a aMode and lay it to the cursor, past the other net's track
    void routeTo( PNS::CONFLICT_MODE aMode, const VECTOR2I& aCursor )
    {
        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_pad );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        m_iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, m_pad->GetPosition() ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE(
                m_router.StartRouting( m_pad->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );
        m_router.Move( aCursor, nullptr );
    }

    /// The route as it is laid now: the points of its traces
    std::vector<VECTOR2I> laid()
    {
        std::vector<VECTOR2I> points;

        PNS::ITEM_SET traces = m_router.Placer()->Traces();

        for( PNS::ITEM* item : traces.Items() )
        {
            if( const PNS::LINE* line = dynamic_cast<const PNS::LINE*>( item ) )
            {
                for( int ii = 0; ii < line->CLine().PointCount(); ii++ )
                    points.push_back( line->CLine().CPoint( ii ) );
            }
        }

        return points;
    }

    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    PAD*                  m_pad = nullptr;
    PNS_KICAD_IFACE_BASE  m_iface;
    PNS::ROUTING_SETTINGS m_settings;
    PNS::ROUTER           m_router;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsConflictMode, CONFLICT_MODE_FIXTURE )


BOOST_AUTO_TEST_CASE( TheCycleStepsIgnoreWalkAroundShoveStopAndRoundAgain )
{
    using M = PNS::CONFLICT_MODE;

    const std::vector<M> order = { M::IGNORE_OBSTACLES, M::WALK_AROUND, M::SHOVE, M::STOP };

    BOOST_REQUIRE_EQUAL( PNS::CONFLICT_MODE_CYCLE.size(), order.size() );

    for( size_t ii = 0; ii < order.size(); ii++ )
    {
        BOOST_CHECK( PNS::CONFLICT_MODE_CYCLE[ii] == order[ii] );
        BOOST_CHECK( PNS::NextConflictMode( order[ii] ) == order[( ii + 1 ) % order.size()] );
    }

    // Four presses from any mode come back to it
    for( M start : order )
    {
        M mode = start;

        for( int press = 0; press < 4; press++ )
            mode = PNS::NextConflictMode( mode );

        BOOST_CHECK( mode == start );
    }
}


BOOST_AUTO_TEST_CASE( EachModeIsStoredAsItsRouterModeAndViolationFlag )
{
    using M = PNS::CONFLICT_MODE;

    PNS::SetConflictMode( m_settings, M::IGNORE_OBSTACLES );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_MarkObstacles );
    BOOST_CHECK( storedOf( m_settings ).areViolationsAllowed );
    BOOST_CHECK( m_settings.AllowDRCViolations() );

    PNS::SetConflictMode( m_settings, M::STOP );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_MarkObstacles );
    BOOST_CHECK( !storedOf( m_settings ).areViolationsAllowed );

    PNS::SetConflictMode( m_settings, M::WALK_AROUND );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_Walkaround );
    BOOST_CHECK( !m_settings.AllowDRCViolations() );

    PNS::SetConflictMode( m_settings, M::SHOVE );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_Shove );

    // Each reads back as itself
    for( M mode : PNS::CONFLICT_MODE_CYCLE )
    {
        PNS::SetConflictMode( m_settings, mode );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( AFreshRouterStartsInShove )
{
    PNS::ROUTING_SETTINGS fresh( nullptr, "" );
    BOOST_CHECK( PNS::ConflictModeOf( fresh ) == PNS::CONFLICT_MODE::SHOVE );
}


/**
 * A route in hand is laid again on each press, for the cursor where it is: after each press it is laid as a route
 * started in that mode and moved to the same cursor is.
 */
BOOST_AUTO_TEST_CASE( EachPressLaysTheRouteInHandAgainWhereTheCursorIs )
{
    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );

    // How a route to the cursor is laid in each mode
    std::vector<std::vector<VECTOR2I>> expected;

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        routeTo( mode, cursor );
        expected.push_back( laid() );
    }

    // The modes lay it differently here, or the test would prove nothing: around the track, through it, or shoving it
    BOOST_REQUIRE( expected[1] != expected[2] );
    BOOST_REQUIRE( expected[1] != expected[3] );

    // Start in Stop, the last, and press round the cycle with the cursor still
    routeTo( PNS::CONFLICT_MODE::STOP, cursor );

    for( size_t press = 0; press < PNS::CONFLICT_MODE_CYCLE.size(); press++ )
    {
        const PNS::CONFLICT_MODE mode = PNS::CycleConflictMode( m_router, cursor, nullptr );

        BOOST_CHECK( mode == PNS::CONFLICT_MODE_CYCLE[press] );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );

        BOOST_TEST_CONTEXT( "press " << press + 1 )
        {
            BOOST_CHECK( laid() == expected[press] );
        }
    }
}


BOOST_AUTO_TEST_CASE( APressKeepsWhatTheRouteHasFixed )
{
    // Walk around, with the first stretch fixed by a click short of the other net's track
    routeTo( PNS::CONFLICT_MODE::WALK_AROUND, VECTOR2I( mm( 12 ), mm( 10 ) ) );
    const VECTOR2I fixed( mm( 12 ), mm( 10 ) );
    m_router.FixRoute( fixed, nullptr, false, false );
    BOOST_REQUIRE( m_router.RoutingInProgress() );

    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );
    m_router.Move( cursor, nullptr );

    // Each press lays again only what follows the fixed point
    for( size_t press = 0; press < PNS::CONFLICT_MODE_CYCLE.size(); press++ )
    {
        PNS::CycleConflictMode( m_router, cursor, nullptr );

        const std::vector<VECTOR2I> points = laid();
        BOOST_REQUIRE( !points.empty() );
        BOOST_CHECK( points.front() == fixed );
        BOOST_CHECK( points.back() == cursor );
    }
}


BOOST_AUTO_TEST_CASE( APressWithNoRouteInHandOnlyStoresTheMode )
{
    PNS::SetConflictMode( m_settings, PNS::CONFLICT_MODE::SHOVE );
    BOOST_CHECK( !m_router.RoutingInProgress() );
    BOOST_CHECK( PNS::CycleConflictMode( m_router, VECTOR2I( mm( 30 ), mm( 10 ) ), nullptr )
                 == PNS::CONFLICT_MODE::STOP );
    BOOST_CHECK( !m_router.RoutingInProgress() );
}


BOOST_AUTO_TEST_SUITE_END()

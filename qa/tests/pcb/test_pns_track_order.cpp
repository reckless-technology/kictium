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
 * @file test_pns_track_order.cpp
 *
 * Two boards that differ only in the order they hold their tracks route the same (#1302): the router takes the item
 * made first where two are equally good, so it makes the items in an order of their own.
 */

#include <boost/test/unit_test.hpp>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <memory>
#include <vector>


namespace
{
VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( aY ) );
}


struct TRACK_SPEC
{
    int      m_id; ///< the last digit of the track's UUID
    int      m_net;
    VECTOR2I m_start;
    VECTOR2I m_end;
};


/// A board holding the tracks given, in the order given, and a router synced to it
struct ORDER_FIXTURE
{
    /// Nets 1 to 3 have a pad each; nets 4 and 5 have none, and aIsPadlessSwapped swaps their codes
    ORDER_FIXTURE( const std::vector<TRACK_SPEC>& aTracks, bool aIsPadlessSwapped = false ) :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( 0.2 ) );

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_track_order.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );

        const std::vector<wxString> names = { wxS( "A" ), wxS( "B" ), wxS( "C" ),
                                              aIsPadlessSwapped ? wxS( "E" ) : wxS( "D" ),
                                              aIsPadlessSwapped ? wxS( "D" ) : wxS( "E" ) };

        for( int code = 1; code <= static_cast<int>( names.size() ); code++ )
        {
            m_nets.push_back( new NETINFO_ITEM( &m_board, names[code - 1], code ) );
            m_board.Add( m_nets.back() );
        }

        for( int i = 0; i < 3; i++ )
        {
            FOOTPRINT* footprint = new FOOTPRINT( &m_board );
            footprint->SetPosition( at( 40 + 2 * i, 40 ) );
            m_board.Add( footprint );

            PAD* pad = new PAD( footprint );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
            pad->SetSize( F_Cu, at( 0.6, 0.6 ) );
            pad->SetLayerSet( PAD::SMDMask() );
            pad->SetNet( m_nets[i] );
            pad->SetPosition( at( 40 + 2 * i, 40 ) );
            footprint->Add( pad );
        }

        for( const TRACK_SPEC& spec : aTracks )
        {
            PCB_TRACK* track = new PCB_TRACK( &m_board );
            track->SetStart( spec.m_start );
            track->SetEnd( spec.m_end );
            track->SetWidth( pcbIUScale.mmToIU( 0.25 ) );
            track->SetLayer( F_Cu );
            track->SetNet( m_nets[spec.m_net - 1] );
            track->SetUuidDirect(
                    KIID( wxString::Format( wxS( "00000000-0000-0000-0000-00000000000%d" ), spec.m_id ) ) );
            m_board.Add( track, ADD_MODE::APPEND );
        }

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~ORDER_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    /// Where each track starts, with its net's name, in the order the router made the tracks
    std::vector<wxString> madeOrder()
    {
        std::vector<std::pair<uint64_t, wxString>> items;

        for( PCB_TRACK* track : m_board.Tracks() )
        {
            PNS::ITEM* item = m_router.GetWorld()->FindItemByParent( track );
            BOOST_REQUIRE( item );
            items.emplace_back( item->SerialNumber(), describe( track ) );
        }

        std::sort( items.begin(), items.end(),
                   []( const auto& aFirst, const auto& aSecond )
                   {
                       return aFirst.first < aSecond.first;
                   } );

        std::vector<wxString> result;

        for( const auto& [serial, description] : items )
            result.push_back( description );

        return result;
    }

    static wxString describe( const BOARD_CONNECTED_ITEM* aItem )
    {
        const PCB_TRACK* track = static_cast<const PCB_TRACK*>( aItem );

        return wxString::Format( wxS( "%s %d,%d %d,%d" ), track->GetNetname(), track->GetStart().x, track->GetStart().y,
                                 track->GetEnd().x, track->GetEnd().y );
    }

    SETTINGS_MANAGER           m_settingsManager;
    BOARD                      m_board;
    wxFileName                 m_rulesFile;
    PNS_KICAD_IFACE_BASE       m_iface;
    PNS::ROUTING_SETTINGS      m_settings;
    PNS::ROUTER                m_router;
    std::vector<NETINFO_ITEM*> m_nets;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PNSTrackOrder )


BOOST_AUTO_TEST_CASE( ItemsAreMadeInTheSameOrder )
{
    // Two tracks share a UUID, as in a damaged or merged board, and the last two are of nets without a pad
    const std::vector<TRACK_SPEC> tracks = { { 1, 1, at( 5, 5 ), at( 10, 5 ) },   { 2, 2, at( 5, 7 ), at( 10, 7 ) },
                                             { 3, 1, at( 5, 9 ), at( 10, 9 ) },   { 3, 1, at( 5, 11 ), at( 10, 11 ) },
                                             { 4, 4, at( 5, 13 ), at( 10, 13 ) }, { 5, 5, at( 5, 15 ), at( 10, 15 ) } };

    const std::vector<TRACK_SPEC> reversed( tracks.rbegin(), tracks.rend() );

    ORDER_FIXTURE forward( tracks );
    ORDER_FIXTURE backward( reversed );
    ORDER_FIXTURE swappedCodes( reversed, true );

    const std::vector<wxString> expected = forward.madeOrder();
    const std::vector<wxString> actual = backward.madeOrder();

    BOOST_CHECK_EQUAL_COLLECTIONS( expected.begin(), expected.end(), actual.begin(), actual.end() );

    // With the codes of the padless nets swapped, the net named D still comes before the net named E
    const std::vector<wxString> swapped = swappedCodes.madeOrder();

    BOOST_REQUIRE_EQUAL( swapped.size(), tracks.size() );
    BOOST_CHECK( swapped[4].StartsWith( wxS( "D " ) ) );
    BOOST_CHECK( swapped[5].StartsWith( wxS( "E " ) ) );
}


BOOST_AUTO_TEST_CASE( TheSameObstacleIsTakenOfTwoEquallyNear )
{
    // A track of each of two nets, mirror images about the path of a third, which meets them at the same distance
    const TRACK_SPEC above = { 1, 1, at( 5, 20.3 ), at( 5, 23 ) };
    const TRACK_SPEC below = { 2, 2, at( 5, 19.7 ), at( 5, 17 ) };

    auto nearest = []( const std::vector<TRACK_SPEC>& aTracks )
    {
        ORDER_FIXTURE fixture( aTracks );

        SHAPE_LINE_CHAIN path;
        path.Append( at( 1, 20 ) );
        path.Append( at( 10, 20 ) );

        PNS::LINE probe;
        probe.SetShape( path );
        probe.SetWidth( pcbIUScale.mmToIU( 0.25 ) );
        probe.SetNet( fixture.m_nets[2] );
        probe.SetLayer( 0 );

        PNS::NODE::OPT_OBSTACLE obstacle = fixture.m_router.GetWorld()->NearestObstacle( &probe );

        BOOST_REQUIRE( obstacle );
        BOOST_REQUIRE( obstacle->m_item->Parent() );

        return ORDER_FIXTURE::describe( static_cast<BOARD_CONNECTED_ITEM*>( obstacle->m_item->Parent() ) );
    };

    BOOST_CHECK_EQUAL( nearest( { above, below } ), nearest( { below, above } ) );
}


BOOST_AUTO_TEST_SUITE_END()

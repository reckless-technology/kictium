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
 * @file test_pns_route_commit.cpp
 *
 * One interactive route is one undo step (#300). The router hands its work to the board through
 * PNS::ROUTER_IFACE::Commit(), and PNS_KICAD_IFACE::Commit() pushes one BOARD_COMMIT, so one Commit() call for the
 * whole route is one undo entry. The route here has three fixing clicks, a via and the click on the target pad, and the
 * interface counts what the router asks of it between the clicks.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <settings/settings_manager.h>

#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>

#include <memory>


namespace
{
/// A router interface that records how often the router asks for a commit, and how many items it adds
class COUNTING_ROUTER_IFACE : public PNS_KICAD_IFACE_BASE
{
public:
    void AddItem( PNS::ITEM* aItem ) override
    {
        PNS_KICAD_IFACE_BASE::AddItem( aItem );
        m_addedItems++;
    }

    void Commit() override { m_commits++; }

    int m_commits = 0;
    int m_addedItems = 0;
};


struct ROUTE_COMMIT_FIXTURE
{
    ROUTE_COMMIT_FIXTURE()
    {
        m_board = std::make_unique<BOARD>();
        m_board->SetCopperLayerCount( 2 );

        NETINFO_ITEM* net = new NETINFO_ITEM( m_board.get(), wxT( "SIG" ), 1 );
        m_board->Add( net );

        m_start = addPad( wxT( "J1" ), VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 10 ) ), net );
        m_end = addPad( wxT( "J2" ), VECTOR2I( pcbIUScale.mmToIU( 35 ), pcbIUScale.mmToIU( 25 ) ), net );
    }

    PAD* addPad( const wxString& aReference, const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( aReference );
        footprint->SetPosition( aPosition );
        m_board->Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, VECTOR2I( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 2 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        return pad;
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    PAD*                   m_start = nullptr;
    PAD*                   m_end = nullptr;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsRouteCommit, ROUTE_COMMIT_FIXTURE )


BOOST_AUTO_TEST_CASE( ThreeFixingClicksAndAViaCommitOnce )
{
    PNS::ROUTER           router;
    COUNTING_ROUTER_IFACE iface;
    PNS::ROUTING_SETTINGS routingSettings( nullptr, "" );

    iface.SetBoard( m_board.get() );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();
    router.LoadSettings( &routingSettings );
    router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );

    PNS::ITEM*     startItem = router.GetWorld()->FindItemByParent( m_start );
    PNS::ITEM*     endItem = router.GetWorld()->FindItemByParent( m_end );
    const VECTOR2I startPoint = m_start->GetPosition();
    const int      pnsFront = iface.GetPNSLayerFromBoardLayer( F_Cu );

    BOOST_REQUIRE( startItem );
    BOOST_REQUIRE( endItem );

    PNS::SIZES_SETTINGS sizes( router.Sizes() );
    iface.SetStartLayerFromPCBNew( F_Cu );
    BOOST_REQUIRE( iface.ImportSizes( sizes, startItem, nullptr, startPoint ) );
    router.UpdateSizes( sizes );

    BOOST_REQUIRE( router.StartRouting( startPoint, startItem, pnsFront ) );

    // Three fixing clicks, each fixing the segments up to it; none is the end of the route
    const std::vector<VECTOR2I> corners = { startPoint + VECTOR2I( pcbIUScale.mmToIU( 8 ), 0 ),
                                            startPoint + VECTOR2I( pcbIUScale.mmToIU( 8 ), pcbIUScale.mmToIU( 6 ) ),
                                            startPoint + VECTOR2I( pcbIUScale.mmToIU( 16 ), pcbIUScale.mmToIU( 6 ) ) };

    for( const VECTOR2I& corner : corners )
    {
        BOOST_REQUIRE( router.Move( corner, nullptr ) );
        BOOST_CHECK( !router.FixRoute( corner, nullptr, false, false ) );
        BOOST_CHECK_EQUAL( iface.m_commits, 0 );
    }

    // A via, placed by the fixing click that follows (the layer then changes, so a second via brings it back)
    for( int via = 0; via < 2; via++ )
    {
        const VECTOR2I viaPoint = corners.back() + VECTOR2I( pcbIUScale.mmToIU( 3 * ( via + 1 ) ), 0 );

        router.ToggleViaPlacement();
        BOOST_REQUIRE( router.Move( viaPoint, nullptr ) );
        BOOST_REQUIRE( router.IsPlacingVia() );
        router.FixRoute( viaPoint, nullptr, false, false );
        BOOST_CHECK_EQUAL( iface.m_commits, 0 );
    }

    // The click on the target pad ends the route, and that is the one commit
    BOOST_REQUIRE( router.Move( m_end->GetPosition(), endItem ) );
    router.FixRoute( m_end->GetPosition(), endItem, false, false );

    if( router.RoutingInProgress() )
        router.CommitRouting();

    BOOST_CHECK_EQUAL( iface.m_commits, 1 );
    BOOST_CHECK_GE( iface.m_addedItems, 5 );
}


BOOST_AUTO_TEST_SUITE_END()

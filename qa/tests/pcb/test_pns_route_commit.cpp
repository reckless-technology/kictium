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
#include <router/pns_placement_algo.h>
#include <router/pns_solid.h>
#include <router/pns_segment.h>
#include <widgets/pcb_heads_up_model.h>
#include <length_delay_calculation/length_delay_calculation.h>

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


/**
 * The heads-up's net length while routing: the net as the board held it when the route began, what the route has fixed
 * since, and the trace being laid. Just before the click on the target pad it is the length the route then has (#218).
 * The segments fixed by earlier clicks are in the router's node, in neither the board nor the placer's trace.
 */
BOOST_AUTO_TEST_CASE( TheHeadsUpCountsTheSegmentsFixedEarlierInTheRoute )
{
    for( PNS::PNS_MODE mode : { PNS::RM_Walkaround, PNS::RM_Shove, PNS::RM_MarkObstacles } )
    {
        for( int fixes : { 0, 1, 2 } )
        {
            PNS::ROUTER           router;
            COUNTING_ROUTER_IFACE iface;
            PNS::ROUTING_SETTINGS routingSettings( nullptr, "" );

            routingSettings.SetMode( mode );
            iface.SetBoard( m_board.get() );
            router.SetInterface( &iface );
            router.ClearWorld();
            router.SyncWorld();
            router.LoadSettings( &routingSettings );
            router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );

            PNS::ITEM*     startItem = router.GetWorld()->FindItemByParent( m_start );
            PNS::ITEM*     endItem = router.GetWorld()->FindItemByParent( m_end );
            const VECTOR2I startPoint = m_start->GetPosition();

            PNS::SIZES_SETTINGS sizes( router.Sizes() );
            iface.SetStartLayerFromPCBNew( F_Cu );
            BOOST_REQUIRE( iface.ImportSizes( sizes, startItem, nullptr, startPoint ) );
            router.UpdateSizes( sizes );
            BOOST_REQUIRE( router.StartRouting( startPoint, startItem, iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );

            const std::vector<VECTOR2I> corners = {
                startPoint + VECTOR2I( pcbIUScale.mmToIU( 8 ), 0 ),
                startPoint + VECTOR2I( pcbIUScale.mmToIU( 8 ), pcbIUScale.mmToIU( 6 ) )
            };

            for( int ii = 0; ii < fixes; ++ii )
            {
                BOOST_REQUIRE( router.Move( corners[ii], nullptr ) );
                router.FixRoute( corners[ii], nullptr, false, false );
            }

            BOOST_REQUIRE( router.Move( m_end->GetPosition(), endItem ) );

            // What the router tool adds up for the heads-up (ROUTER_TOOL::updateHeadsUpRoute)
            const PNS::NET_HANDLE             net = router.GetCurrentNets()[0];
            std::optional<HEADS_UP_HIGHLIGHT> board = HeadsUpHighlight( *m_board, 1 );
            const long long                   headsUp = ( board ? board->length : 0 )
                                                        + HeadsUpFixedRouteLength( router.Placer()->CurrentNode(), net )
                                                        + HeadsUpRouteLengths( router.Placer()->Traces() ).laid;

            router.FixRoute( m_end->GetPosition(), endItem, false, false );

            if( router.RoutingInProgress() )
                router.CommitRouting();

            // The route as it was committed: no vias and no pad-to-die length here, so its segments' length is what
            // the length tuner reports for it
            std::set<PNS::ITEM*> routed;
            router.GetWorld()->AllItemsInNet( net, routed, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
            long long routedLength = 0;

            for( const PNS::ITEM* item : routed )
            {
                if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
                    routedLength += segment->Seg().Length();
            }

            BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) << ", " << fixes << " fixing clicks" )
            {
                BOOST_CHECK_GT( routedLength, 0 );
                BOOST_CHECK_EQUAL( headsUp, routedLength );
            }
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

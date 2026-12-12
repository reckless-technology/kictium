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
 * @file test_pns_loop_removal.cpp
 *
 * What the interactive router's loop removal covers (#520, R5 of the routing study). A hand router reroutes a
 * connection by starting at one end of an existing track of the net, moving to the other end and clicking on it. When
 * the new route ends on an item of its own net, the router deletes the old path that the new one makes redundant. Each
 * case here builds a board with an old path, drives the router the way the tool does (start, move, fix, commit) with
 * loop removal on, and checks which tracks and vias are left in the router's world, which is what the commit writes to
 * the board.
 *
 * The cases that name a gap assert the result a hand router expects and are marked as expected failures, so the suite
 * stays green and fails the day the router is fixed and the marker has to go.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>

#include <router/pns_arc.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <router/pns_via.h>

#include <memory>
#include <set>
#include <vector>


namespace
{
/// What is left of one net in the router's world after a route is committed
struct LEFT_ON_BOARD
{
    struct SEGMENT_LEFT
    {
        VECTOR2I m_start;
        VECTOR2I m_end;
        int      m_width;
    };

    std::vector<SEGMENT_LEFT> m_segments;
    int                       m_arcCount = 0;
    std::vector<VECTOR2I>     m_vias;

    /// True when a straight segment of the net has an end at the point
    bool HasSegmentEndAt( const VECTOR2I& aPoint ) const
    {
        for( const SEGMENT_LEFT& segment : m_segments )
        {
            if( segment.m_start == aPoint || segment.m_end == aPoint )
                return true;
        }

        return false;
    }

    bool HasViaAt( const VECTOR2I& aPoint ) const
    {
        return std::find( m_vias.begin(), m_vias.end(), aPoint ) != m_vias.end();
    }
};


/// One reroute: the clicks that fix its corners before the end, and the width it starts with
struct REROUTE
{
    /// A point at which the route is fixed, and the track width the route has from there on
    struct FIXING_CLICK
    {
        VECTOR2I m_point;
        int      m_widthAfterwards;
    };

    std::vector<FIXING_CLICK> m_fixingClicks;
    bool                      m_isRemovingLoops = true;
    int                       m_width = 0;
};


struct LOOP_REMOVAL_FIXTURE
{
    LOOP_REMOVAL_FIXTURE()
    {
        m_board = std::make_unique<BOARD>();
        m_board->SetCopperLayerCount( 2 );

        m_net = new NETINFO_ITEM( m_board.get(), wxT( "SIG" ), 1 );
        m_board->Add( m_net );

        m_left = addPad( wxT( "J1" ), point( 5, 10 ) );
        m_right = addPad( wxT( "J2" ), point( 35, 10 ) );
    }

    static int mm( double aMillimeters ) { return pcbIUScale.mmToIU( aMillimeters ); }

    static VECTOR2I point( double aX, double aY ) { return VECTOR2I( mm( aX ), mm( aY ) ); }

    PAD* addPad( const wxString& aReference, const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( aReference );
        footprint->SetPosition( aPosition );
        m_board->Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 1 ), mm( 1 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( m_net );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        return pad;
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, double aWidth, PCB_LAYER_ID aLayer = F_Cu )
    {
        PCB_TRACK* track = new PCB_TRACK( m_board.get() );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( mm( aWidth ) );
        track->SetLayer( aLayer );
        track->SetNet( m_net );
        m_board->Add( track );
        return track;
    }

    PCB_ARC* addArc( const VECTOR2I& aStart, const VECTOR2I& aMid, const VECTOR2I& aEnd, double aWidth )
    {
        PCB_ARC* arc = new PCB_ARC( m_board.get() );
        arc->SetStart( aStart );
        arc->SetMid( aMid );
        arc->SetEnd( aEnd );
        arc->SetWidth( mm( aWidth ) );
        arc->SetLayer( F_Cu );
        arc->SetNet( m_net );
        m_board->Add( arc );
        return arc;
    }

    PCB_VIA* addVia( const VECTOR2I& aPosition )
    {
        PCB_VIA* via = new PCB_VIA( m_board.get() );
        via->SetPadstackMode( PADSTACK::MODE::NORMAL );
        via->SetPosition( aPosition );
        via->SetLayerPair( F_Cu, B_Cu );
        via->SetDrill( mm( 0.3 ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, mm( 0.6 ) );
        via->SetNet( m_net );
        m_board->Add( via );
        return via;
    }

    /// The old path of the common case: from the left pad round the top to the right pad, 45 degree corners
    PCB_TRACK* addDetourOverTheTop( double aWidthOfMiddle = 0.25 )
    {
        addTrack( point( 5, 10 ), point( 15, 20 ), 0.25 );
        PCB_TRACK* middle = addTrack( point( 15, 20 ), point( 25, 20 ), aWidthOfMiddle );
        addTrack( point( 25, 20 ), point( 35, 10 ), 0.25 );
        return middle;
    }

    /// The parts of the old path that changes layer, which a case may lock
    struct DETOUR_THROUGH_VIAS
    {
        PCB_VIA*   m_firstVia;
        PCB_TRACK* m_bottom;
        PCB_VIA*   m_secondVia;
    };

    /// An old path that changes layer: from the left pad down through a via, along the bottom and up to the right pad
    DETOUR_THROUGH_VIAS addDetourThroughAViaPair()
    {
        DETOUR_THROUGH_VIAS detour;

        addTrack( point( 5, 10 ), point( 10, 15 ), 0.25 );
        detour.m_firstVia = addVia( point( 10, 15 ) );
        detour.m_bottom = addTrack( point( 10, 15 ), point( 30, 15 ), 0.25, B_Cu );
        detour.m_secondVia = addVia( point( 30, 15 ) );
        addTrack( point( 30, 15 ), point( 35, 10 ), 0.25 );
        return detour;
    }

    /**
     * Route as the tool does: start on the left pad, fix at each click, move to the end and click there, which
     * commits the route. The end item is what the cursor is over, as the tool finds it.
     */
    LEFT_ON_BOARD routeAsTheToolDoes( const VECTOR2I& aEndPoint, BOARD_ITEM* aEndParent, const REROUTE& aReroute )
    {
        PNS::ROUTER           router;
        PNS_KICAD_IFACE_BASE  iface;
        PNS::ROUTING_SETTINGS routingSettings( nullptr, "" );

        routingSettings.SetRemoveLoops( aReroute.m_isRemovingLoops );

        iface.SetBoard( m_board.get() );
        router.SetInterface( &iface );
        router.ClearWorld();
        router.SyncWorld();
        router.LoadSettings( &routingSettings );
        router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );

        PNS::ITEM*     startItem = router.GetWorld()->FindItemByParent( m_left );
        PNS::ITEM*     endItem = router.GetWorld()->FindItemByParent( aEndParent );
        const VECTOR2I startPoint = m_left->GetPosition();

        BOOST_REQUIRE( startItem );
        BOOST_REQUIRE( endItem );

        PNS::SIZES_SETTINGS sizes( router.Sizes() );
        iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( iface.ImportSizes( sizes, startItem, nullptr, startPoint ) );
        sizes.SetTrackWidth( aReroute.m_width );
        sizes.SetTrackWidthIsExplicit( true );
        router.UpdateSizes( sizes );

        BOOST_REQUIRE( router.StartRouting( startPoint, startItem, iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );

        for( const REROUTE::FIXING_CLICK& click : aReroute.m_fixingClicks )
        {
            BOOST_REQUIRE( router.Move( click.m_point, nullptr ) );
            router.FixRoute( click.m_point, nullptr, false, false );

            if( click.m_widthAfterwards != sizes.TrackWidth() )
            {
                sizes.SetTrackWidth( click.m_widthAfterwards );
                router.UpdateSizes( sizes );
            }
        }

        BOOST_REQUIRE( router.Move( aEndPoint, endItem ) );
        router.FixRoute( aEndPoint, endItem, false, false );

        if( router.RoutingInProgress() )
            router.CommitRouting();

        std::set<PNS::ITEM*> items;
        router.GetWorld()->AllItemsInNet( startItem->Net(), items,
                                          PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T | PNS::ITEM::VIA_T );

        LEFT_ON_BOARD left;

        for( PNS::ITEM* item : items )
        {
            if( item->Kind() == PNS::ITEM::SEGMENT_T )
            {
                const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( item );
                left.m_segments.push_back( { segment->Seg().A, segment->Seg().B, segment->Width() } );
            }
            else if( item->Kind() == PNS::ITEM::ARC_T )
            {
                left.m_arcCount++;
            }
            else
            {
                left.m_vias.push_back( static_cast<const PNS::VIA*>( item )->Pos() );
            }
        }

        return left;
    }

    /// The common reroute: straight from the left pad to the right pad at the width of the old path
    LEFT_ON_BOARD rerouteStraight( REROUTE aReroute = REROUTE() )
    {
        if( !aReroute.m_width )
            aReroute.m_width = mm( 0.25 );

        return routeAsTheToolDoes( m_right->GetPosition(), m_right, aReroute );
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    NETINFO_ITEM*          m_net = nullptr;
    PAD*                   m_left = nullptr;
    PAD*                   m_right = nullptr;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsLoopRemoval, LOOP_REMOVAL_FIXTURE )


BOOST_AUTO_TEST_CASE( ControlWithoutAnOldPathLeavesTheNewRoute )
{
    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK_EQUAL( left.m_segments.size(), 1u );
    BOOST_CHECK( left.HasSegmentEndAt( m_left->GetPosition() ) );
    BOOST_CHECK( left.HasSegmentEndAt( m_right->GetPosition() ) );
}


BOOST_AUTO_TEST_CASE( LoopOnOneLayerRemovesTheOldPath )
{
    addDetourOverTheTop();

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( !left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( !left.HasSegmentEndAt( point( 25, 20 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 1u );
}


BOOST_AUTO_TEST_CASE( LoopRemovalOffKeepsTheOldPath )
{
    addDetourOverTheTop();

    REROUTE plan;
    plan.m_isRemovingLoops = false;

    const LEFT_ON_BOARD left = rerouteStraight( plan );

    BOOST_CHECK( left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( left.HasSegmentEndAt( point( 25, 20 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 4u );
}


BOOST_AUTO_TEST_CASE( LockedOldTrackKeepsTheOldPath )
{
    addTrack( point( 5, 10 ), point( 15, 20 ), 0.25 );
    addTrack( point( 15, 20 ), point( 25, 20 ), 0.25 )->SetLocked( true );
    addTrack( point( 25, 20 ), point( 35, 10 ), 0.25 );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( left.HasSegmentEndAt( point( 25, 20 ) ) );
}


BOOST_AUTO_TEST_CASE( LoopThroughAnArcRemovesTheOldPath )
{
    addTrack( point( 5, 10 ), point( 10, 15 ), 0.25 );
    addArc( point( 10, 15 ), point( 20, 20 ), point( 30, 15 ), 0.25 );
    addTrack( point( 30, 15 ), point( 35, 10 ), 0.25 );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK_EQUAL( left.m_arcCount, 0 );
    BOOST_CHECK( !left.HasSegmentEndAt( point( 10, 15 ) ) );
    BOOST_CHECK( !left.HasSegmentEndAt( point( 30, 15 ) ) );
}


/**
 * The old path goes down through one via and up through another. A line is a chain of segments on one layer and ends
 * at a via, so the old path is three lines and none joins the two joints the new line joins: loop removal walks from
 * one joint to the other through the vias, and the vias go with the tracks (#541).
 */
BOOST_AUTO_TEST_CASE( LoopThroughAViaPairRemovesTheOldPath )
{
    addDetourThroughAViaPair();

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( !left.HasViaAt( point( 10, 15 ) ) );
    BOOST_CHECK( !left.HasViaAt( point( 30, 15 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 1u );
}


BOOST_AUTO_TEST_CASE( LockedViaKeepsTheOldPathThroughIt )
{
    addDetourThroughAViaPair().m_firstVia->SetLocked( true );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( left.HasViaAt( point( 10, 15 ) ) );
    BOOST_CHECK( left.HasViaAt( point( 30, 15 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 4u );
}


BOOST_AUTO_TEST_CASE( LockedTrackBetweenTheViasKeepsTheOldPath )
{
    addDetourThroughAViaPair().m_bottom->SetLocked( true );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( left.HasViaAt( point( 10, 15 ) ) );
    BOOST_CHECK( left.HasViaAt( point( 30, 15 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 4u );
}


BOOST_AUTO_TEST_CASE( ViaThatAlsoFeedsABranchKeepsTheOldPath )
{
    // A track on the bottom leaves the first via for somewhere else, so the old path is not only a loop
    addDetourThroughAViaPair();
    addTrack( point( 10, 15 ), point( 10, 25 ), 0.25, B_Cu );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( left.HasViaAt( point( 10, 15 ) ) );
    BOOST_CHECK( left.HasViaAt( point( 30, 15 ) ) );
    BOOST_CHECK( left.HasSegmentEndAt( point( 10, 25 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 5u );
}


/**
 * The old path's width changes along the way. NODE::FixupVirtualVias (pns_node.cpp) puts a virtual via at every joint
 * where two segments differ in width, and a line assembled the plain way ends at one, so loop removal assembles the
 * old path through them (#542). A width change in the new route is the next case: the virtual vias are made once, when
 * the world is read, and the new line is added to a branch afterwards.
 */
BOOST_AUTO_TEST_CASE( LoopAcrossAWidthChangeInTheOldPathRemovesTheOldPath )
{
    addDetourOverTheTop( 0.5 );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( !left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( !left.HasSegmentEndAt( point( 25, 20 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 1u );
}


BOOST_AUTO_TEST_CASE( LoopAcrossAWidthChangeInTheNewRouteRemovesTheOldPath )
{
    addDetourOverTheTop();

    // The new route is fixed at its middle, and the width changes there
    REROUTE plan;
    plan.m_fixingClicks.push_back( { point( 20, 10 ), mm( 0.5 ) } );

    const LEFT_ON_BOARD left = rerouteStraight( plan );

    BOOST_CHECK( !left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( !left.HasSegmentEndAt( point( 25, 20 ) ) );
    BOOST_CHECK_EQUAL( left.m_segments.size(), 2u );
}


BOOST_AUTO_TEST_CASE( LoopPassingAnotherPadKeepsTheOldPathThatConnectsIt )
{
    // The old path runs through a third pad of the net: dropping it would leave that pad unconnected
    PAD* middle = addPad( wxT( "J3" ), point( 20, 20 ) );
    addTrack( point( 5, 10 ), point( 15, 20 ), 0.25 );
    addTrack( point( 15, 20 ), middle->GetPosition(), 0.25 );
    addTrack( middle->GetPosition(), point( 25, 20 ), 0.25 );
    addTrack( point( 25, 20 ), point( 35, 10 ), 0.25 );

    const LEFT_ON_BOARD left = rerouteStraight();

    BOOST_CHECK( left.HasSegmentEndAt( middle->GetPosition() ) );
}


BOOST_AUTO_TEST_CASE( EndingOnTheMiddleOfAnOldTrackRemovesTheStretchBetween )
{
    // The new route runs along and up to the middle of the old path's top segment, so the old path from the left pad
    // to there is the loop. The rest of the old path to the right pad stays: it is now the only way to that pad.
    PCB_TRACK* top = addDetourOverTheTop();

    REROUTE plan;
    plan.m_width = mm( 0.25 );
    plan.m_fixingClicks.push_back( { point( 20, 10 ), mm( 0.25 ) } );

    const LEFT_ON_BOARD left = routeAsTheToolDoes( point( 20, 20 ), top, plan );

    BOOST_CHECK( !left.HasSegmentEndAt( point( 15, 20 ) ) );
    BOOST_CHECK( left.HasSegmentEndAt( point( 25, 20 ) ) );
    BOOST_CHECK( left.HasSegmentEndAt( m_right->GetPosition() ) );
}


BOOST_AUTO_TEST_SUITE_END()

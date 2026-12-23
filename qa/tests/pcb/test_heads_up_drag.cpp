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
 * @file test_heads_up_drag.cpp
 *
 * The heads-up display's drag line read from a router that drags a real track (#514): what the drag holds, how it
 * treats what is in its way, whether it can be put down where it is, and the dragged net's length as the drag changes
 * it. The router tool asks HeadsUpDragFromRouter() for the line on every move of a drag.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <optional>
#include <set>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_heads_up_model.h>

#include <router/pns_arc.h>
#include <router/pns_drag_algo.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The copper of a net in a router node: its tracks and arcs, as the drag line counts them
long long netCopperLength( PNS::NODE* aNode, PNS::NET_HANDLE aNet )
{
    std::set<PNS::ITEM*> items;
    aNode->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
    long long length = 0;

    for( const PNS::ITEM* item : items )
    {
        if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
            length += segment->Seg().Length();
        else if( const PNS::ARC* arc = dynamic_cast<const PNS::ARC*>( item ) )
            length += KiROUND( arc->CArc().GetLength() );
    }

    return length;
}


/**
 * A track of net SIG straight between two pads, a track of another net below it, and a pad of that net further down,
 * with a router on the board ready to drag.
 */
struct HEADS_UP_DRAG_FIXTURE
{
    HEADS_UP_DRAG_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board = std::make_unique<BOARD>();
        m_board->SetCopperLayerCount( 2 );

        m_net = new NETINFO_ITEM( m_board.get(), wxT( "SIG" ), 1 );
        m_board->Add( m_net );

        NETINFO_ITEM* other = new NETINFO_ITEM( m_board.get(), wxT( "OTHER" ), 2 );
        m_board->Add( other );

        addPad( wxT( "J1" ), VECTOR2I( mm( 5 ), mm( 10 ) ), m_net );
        addPad( wxT( "J2" ), VECTOR2I( mm( 35 ), mm( 10 ) ), m_net );
        m_track = addTrack( VECTOR2I( mm( 5 ), mm( 10 ) ), VECTOR2I( mm( 35 ), mm( 10 ) ), m_net );

        addTrack( VECTOR2I( mm( 15 ), mm( 16 ) ), VECTOR2I( mm( 25 ), mm( 16 ) ), other );
        addPad( wxT( "J3" ), VECTOR2I( mm( 20 ), mm( 22 ) ), other );

        m_iface.SetBoard( m_board.get() );
        m_router.SetInterface( &m_iface );
        m_router.ClearWorld();
        m_router.SyncWorld();
        m_router.LoadSettings( &m_settings );
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( m_board.get() );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( mm( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( aNet );
        m_board->Add( track );
        return track;
    }

    void addPad( const wxString& aReference, const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( aReference );
        footprint->SetPosition( aPosition );
        m_board->Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 2 ), mm( 2 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
    }

    /// Start dragging the middle of the SIG track, as the router tool does
    void startDrag( PNS::PNS_MODE aMode, int aDragMode )
    {
        m_settings.SetMode( aMode );

        PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( m_track );
        BOOST_REQUIRE( segment );
        BOOST_REQUIRE( m_router.StartDragging( VECTOR2I( mm( 20 ), mm( 10 ) ), segment, aDragMode ) );
    }

    /// The board's length of the net before the drag, as the router tool measures it once per drag
    long long boardLength() const
    {
        std::optional<HEADS_UP_HIGHLIGHT> highlight = HeadsUpHighlight( *m_board, m_net->GetNetCode() );
        BOOST_REQUIRE( highlight );
        return highlight->length;
    }

    /// Move the drag and read its line, as the router tool does on every move
    HEADS_UP_DRAG moveTo( const VECTOR2I& aPoint, bool aIsFreeAngle = false )
    {
        m_router.Move( aPoint, nullptr );
        std::optional<HEADS_UP_DRAG> drag = HeadsUpDragFromRouter( m_router, aIsFreeAngle, boardLength(), true );
        BOOST_REQUIRE( drag );
        return *drag;
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    NETINFO_ITEM*          m_net = nullptr;
    PCB_TRACK*             m_track = nullptr;
    PNS_KICAD_IFACE_BASE   m_iface;
    PNS::ROUTING_SETTINGS  m_settings;
    PNS::ROUTER            m_router;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( HeadsUpDrag, HEADS_UP_DRAG_FIXTURE )


BOOST_AUTO_TEST_CASE( NoLineWhenTheRouterIsNotDragging )
{
    BOOST_CHECK( !HeadsUpDragFromRouter( m_router, false, 0, true ) );

    startDrag( PNS::RM_Shove, PNS::DM_ANY );
    BOOST_CHECK( HeadsUpDragFromRouter( m_router, false, 0, true ) );

    m_router.StopRouting();
    BOOST_CHECK( !HeadsUpDragFromRouter( m_router, false, 0, true ) );
}


BOOST_AUTO_TEST_CASE( TheLengthFollowsTheDragAndIsWhatTheDragPutsDown )
{
    const PNS::NET_HANDLE net = m_router.GetWorld()->FindItemByParent( m_track )->Net();
    const long long       worldBefore = netCopperLength( m_router.GetWorld(), net );
    const long long       before = boardLength();

    startDrag( PNS::RM_Shove, PNS::DM_ANY );

    const HEADS_UP_DRAG drag = moveTo( VECTOR2I( mm( 20 ), mm( 13 ) ) );

    BOOST_CHECK( drag.item == HEADS_UP_DRAG_ITEM::TRACK );
    BOOST_CHECK( !drag.isFreeAngle );
    BOOST_CHECK( drag.routerMode == HEADS_UP_ROUTER_MODE::SHOVE );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::LEGAL );
    BOOST_CHECK_EQUAL( drag.netName, wxS( "SIG" ) );

    // Pulled 3 mm off its line between two fixed ends, the track is longer than it was
    BOOST_CHECK_GT( drag.netLength, before );

    // and a click puts down exactly the length the line said
    BOOST_REQUIRE( m_router.FixRoute( VECTOR2I( mm( 20 ), mm( 13 ) ), nullptr, false, false ) );

    BOOST_CHECK_EQUAL( drag.netLength - before, netCopperLength( m_router.GetWorld(), net ) - worldBefore );
}


BOOST_AUTO_TEST_CASE( HighlightingCollisionsSaysAViolationWhereTheCursorIsAndLegalOffIt )
{
    startDrag( PNS::RM_MarkObstacles, PNS::DM_ANY );

    // Onto the other net's track
    HEADS_UP_DRAG drag = moveTo( VECTOR2I( mm( 20 ), mm( 16 ) ) );
    BOOST_CHECK( drag.routerMode == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::VIOLATION );

    // and the dragged copper does collide there
    bool isColliding = false;

    PNS::ITEM_SET colliding = m_router.GetDragger()->Traces();

    for( PNS::ITEM* item : colliding.Items() )
        isColliding |= static_cast<bool>( m_router.GetDragger()->CurrentNode()->CheckColliding( item ) );

    BOOST_CHECK( isColliding );

    // and off it again: the line follows every move
    drag = moveTo( VECTOR2I( mm( 20 ), mm( 13 ) ) );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::LEGAL );
}


BOOST_AUTO_TEST_CASE( ADragCalledLegalCollidesWithNothing )
{
    startDrag( PNS::RM_Shove, PNS::DM_ANY );

    // Pulled past the other net's track towards its pad: the shove moves the track aside and stops the dragged one
    // short of the pad, so the drag can be put down where it is
    const HEADS_UP_DRAG drag = moveTo( VECTOR2I( mm( 20 ), mm( 22 ) ) );
    BOOST_CHECK( drag.routerMode == HEADS_UP_ROUTER_MODE::SHOVE );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::LEGAL );

    PNS::DRAG_ALGO* dragger = m_router.GetDragger();
    BOOST_REQUIRE( dragger );

    PNS::ITEM_SET traces = dragger->Traces();
    BOOST_REQUIRE_GT( traces.Count(), 0 );

    for( PNS::ITEM* item : traces.Items() )
        BOOST_CHECK( !dragger->CurrentNode()->CheckColliding( item ) );
}


BOOST_AUTO_TEST_CASE( AFreeAngleDragOnlyHighlightsCollisions )
{
    startDrag( PNS::RM_Shove, PNS::DM_ANY | PNS::DM_FREE_ANGLE );

    // A free-angle drag of a segment's middle drags a new corner there (PNS::DRAGGER), and says so
    const HEADS_UP_DRAG drag = moveTo( VECTOR2I( mm( 20 ), mm( 16 ) ), true );
    BOOST_CHECK( drag.item == HEADS_UP_DRAG_ITEM::CORNER );
    BOOST_CHECK( drag.isFreeAngle );
    BOOST_CHECK( drag.routerMode == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::VIOLATION );
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0],
                       wxS( "Drag Corner Free-angle:Highlight collisions, Violates DRC" ) );
}


BOOST_AUTO_TEST_SUITE_END()

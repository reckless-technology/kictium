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
 * @file test_pns_free_angle_drag.cpp
 *
 * A free-angle drag which grabs a track in the middle of a segment drags a corner, and never one which is the track's
 * end on a pad, a via or a junction (#1129): it drags the segment's other corner if that is free, and otherwise makes
 * a new corner where the track was grabbed.  Held here at the router, in shove mode, by what the drag leaves connected.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <memory>
#include <set>
#include <vector>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <zone.h>
#include <settings/settings_manager.h>

#include <router/pns_arc.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_via.h>


namespace
{
VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( aY ) );
}


/// A router on an empty board with one net, which each case fills with pads, vias and 0.25 mm tracks
struct FREE_ANGLE_DRAG_FIXTURE
{
    FREE_ANGLE_DRAG_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board = std::make_unique<BOARD>();
        m_board->SetCopperLayerCount( 2 );

        m_net = new NETINFO_ITEM( m_board.get(), wxT( "SIG" ), 1 );
        m_board->Add( m_net );

        m_iface.SetBoard( m_board.get() );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_settings.SetMode( PNS::RM_Shove );
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PCB_TRACK* track = new PCB_TRACK( m_board.get() );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( pcbIUScale.mmToIU( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( m_net );
        m_board->Add( track );
        return track;
    }

    PCB_ARC* addArc( const VECTOR2I& aStart, const VECTOR2I& aMid, const VECTOR2I& aEnd )
    {
        PCB_ARC* arc = new PCB_ARC( m_board.get() );
        arc->SetStart( aStart );
        arc->SetMid( aMid );
        arc->SetEnd( aEnd );
        arc->SetWidth( pcbIUScale.mmToIU( 0.25 ) );
        arc->SetLayer( F_Cu );
        arc->SetNet( m_net );
        m_board->Add( arc );
        return arc;
    }

    void addPad( const VECTOR2I& aPosition )
    {
        FOOTPRINT* footprint = new FOOTPRINT( m_board.get() );
        footprint->SetReference( wxString::Format( wxT( "J%zu" ), m_board->Footprints().size() + 1 ) );
        footprint->SetPosition( aPosition );
        m_board->Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, at( 1, 1 ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( m_net );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        m_pads.push_back( footprint );
    }

    void addVia( const VECTOR2I& aPosition )
    {
        PCB_VIA* via = new PCB_VIA( m_board.get() );
        via->SetPosition( aPosition );
        via->SetDrill( pcbIUScale.mmToIU( 0.3 ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.6 ) );
        via->SetViaType( VIATYPE::THROUGH );
        via->SetNet( m_net );
        m_board->Add( via );
    }

    /// A square zone of a net with its fill, as the board has it after a refill
    ZONE* addZone( const VECTOR2I& aCenter, double aSize, NETINFO_ITEM* aNet )
    {
        ZONE* zone = new ZONE( m_board.get() );
        zone->SetLayer( F_Cu );
        zone->SetNet( aNet );
        const int      half = pcbIUScale.mmToIU( aSize / 2 );
        SHAPE_POLY_SET fill;
        fill.NewOutline();

        for( const VECTOR2I& corner :
             { VECTOR2I( -half, -half ), VECTOR2I( half, -half ), VECTOR2I( half, half ), VECTOR2I( -half, half ) } )
        {
            zone->AppendCorner( aCenter + corner, -1 );
            fill.Append( aCenter + corner );
        }

        zone->SetFilledPolysList( F_Cu, fill );
        zone->SetIsFilled( true );
        m_board->Add( zone );
        return zone;
    }

    /// Drags a track from a point to another with no angle restriction, as the router tool does, and puts it down
    void drag( PCB_TRACK* aTrack, const VECTOR2I& aGrab, const VECTOR2I& aTo )
    {
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( aTrack );
        BOOST_REQUIRE( segment );
        m_draggedNet = segment->Net();

        PNS::ITEM_SET items;
        items.Add( segment );
        BOOST_REQUIRE( m_router.StartDragging( aGrab, items, PNS::DM_ANY | PNS::DM_FREE_ANGLE ) );

        m_router.Move( aTo, nullptr );
        BOOST_REQUIRE( m_router.FixRoute( aTo, nullptr, false, false ) );
        m_router.StopRouting();
    }

    /// The net's segments in the router's world, once the drag is put down
    std::vector<SEG> segments()
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( m_draggedNet, items, PNS::ITEM::SEGMENT_T );
        std::vector<SEG> segs;

        for( const PNS::ITEM* item : items )
            segs.push_back( static_cast<const PNS::SEGMENT*>( item )->Seg() );

        return segs;
    }

    /// The net's arcs in the router's world, once the drag is put down
    std::vector<SHAPE_ARC> arcs()
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( m_draggedNet, items, PNS::ITEM::ARC_T );
        std::vector<SHAPE_ARC> result;

        for( const PNS::ITEM* item : items )
            result.push_back( static_cast<const PNS::ARC*>( item )->CArc() );

        return result;
    }

    /// Whether an arc is left as it was laid, whichever way round the drag put it down
    bool hasArc( const VECTOR2I& aStart, const VECTOR2I& aMid, const VECTOR2I& aEnd )
    {
        const double           radius = SHAPE_ARC( aStart, aMid, aEnd, 0 ).GetRadius();
        std::vector<SHAPE_ARC> found = arcs();

        return std::any_of( found.begin(), found.end(),
                            [&]( const SHAPE_ARC& aArc )
                            {
                                return ( ( aArc.GetP0() == aStart && aArc.GetP1() == aEnd )
                                         || ( aArc.GetP0() == aEnd && aArc.GetP1() == aStart ) )
                                       && std::abs( aArc.GetRadius() - radius ) < 100.0;
                            } );
    }

    /// How many segments end at a point
    int endsAt( const VECTOR2I& aPoint )
    {
        std::vector<SEG> segs = segments();

        return std::count_if( segs.begin(), segs.end(),
                              [&]( const SEG& aSeg )
                              {
                                  return aSeg.A == aPoint || aSeg.B == aPoint;
                              } );
    }

    /// Whether the segments and arcs lead from one point to another, joined end to end
    bool isJoined( const VECTOR2I& aFrom, const VECTOR2I& aTo )
    {
        std::vector<SEG> segs = segments();

        for( const SHAPE_ARC& arc : arcs() )
            segs.emplace_back( arc.GetP0(), arc.GetP1() );

        std::vector<VECTOR2I> reached = { aFrom };

        for( size_t i = 0; i < reached.size(); i++ )
        {
            for( const SEG& seg : segs )
            {
                for( const auto& [near, far] : { std::pair( seg.A, seg.B ), std::pair( seg.B, seg.A ) } )
                {
                    if( near == reached[i] && std::find( reached.begin(), reached.end(), far ) == reached.end() )
                        reached.push_back( far );
                }
            }
        }

        return std::find( reached.begin(), reached.end(), aTo ) != reached.end();
    }

    SETTINGS_MANAGER        m_settingsManager;
    std::vector<FOOTPRINT*> m_pads;
    std::unique_ptr<BOARD>  m_board;
    NETINFO_ITEM*           m_net = nullptr;
    PNS::NET_HANDLE         m_draggedNet = nullptr;
    PNS_KICAD_IFACE_BASE    m_iface;
    PNS::ROUTING_SETTINGS   m_settings;
    PNS::ROUTER             m_router;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsFreeAngleDrag, FREE_ANGLE_DRAG_FIXTURE )


BOOST_AUTO_TEST_CASE( ATrackBetweenTwoPadsGetsANewCornerWhereItIsGrabbed )
{
    addPad( at( 10, 20 ) );
    addPad( at( 20, 20 ) );

    for( double grab : { 14.0, 15.0, 16.0 } )
    {
        BOOST_TEST_CONTEXT( "grabbed at x = " << grab )
        {
            PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );
            drag( track, at( grab, 20 ), at( grab, 19 ) );

            BOOST_CHECK_EQUAL( segments().size(), 2 );
            BOOST_CHECK( isJoined( at( 10, 20 ), at( grab, 19 ) ) );
            BOOST_CHECK( isJoined( at( grab, 19 ), at( 20, 20 ) ) );

            m_board->Delete( track );
        }
    }
}


BOOST_AUTO_TEST_CASE( AHeldEndStaysAndTheFreeEndOfTheSegmentMoves )
{
    addPad( at( 10, 20 ) );

    // Either way round, the pad at the segment's start or at its end
    for( bool isPadFirst : { true, false } )
    {
        for( double grab : { 14.0, 15.0, 16.0 } )
        {
            BOOST_TEST_CONTEXT( "grabbed at x = " << grab << ", pad first: " << isPadFirst )
            {
                PCB_TRACK* track =
                        isPadFirst ? addTrack( at( 10, 20 ), at( 20, 20 ) ) : addTrack( at( 20, 20 ), at( 10, 20 ) );
                drag( track, at( grab, 20 ), at( grab, 19 ) );

                BOOST_CHECK_EQUAL( segments().size(), 1 );
                BOOST_CHECK( isJoined( at( 10, 20 ), at( grab, 19 ) ) );

                // The drag put down a segment of its own in place of the board's one
                m_board->Delete( track );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheEndSegmentOfALongerLineDragsItsInnerCorner )
{
    addPad( at( 10, 20 ) );
    addPad( at( 26, 26 ) );

    // The pad's end is the line's first point in one and its last in the other
    for( bool isFirst : { true, false } )
    {
        for( double grab : { 14.0, 16.0 } )
        {
            BOOST_TEST_CONTEXT( "grabbed at x = " << grab << ", first segment: " << isFirst )
            {
                PCB_TRACK* end =
                        isFirst ? addTrack( at( 10, 20 ), at( 20, 20 ) ) : addTrack( at( 20, 20 ), at( 10, 20 ) );
                PCB_TRACK* next =
                        isFirst ? addTrack( at( 20, 20 ), at( 26, 26 ) ) : addTrack( at( 26, 26 ), at( 20, 20 ) );
                drag( end, at( grab, 20 ), at( grab, 19 ) );

                BOOST_CHECK_EQUAL( segments().size(), 2 );
                BOOST_CHECK( isJoined( at( 10, 20 ), at( grab, 19 ) ) );
                BOOST_CHECK( isJoined( at( grab, 19 ), at( 26, 26 ) ) );

                m_board->Delete( end );
                m_board->Delete( next );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheStemOfATeeStaysOnItsJunction )
{
    addPad( at( 10, 20 ) );
    addPad( at( 30, 20 ) );
    addTrack( at( 10, 20 ), at( 20, 20 ) );
    addTrack( at( 20, 20 ), at( 30, 20 ) );

    // A stem which hangs free, then one to a pad
    for( bool isOnPad : { false, true } )
    {
        BOOST_TEST_CONTEXT( "stem on a pad: " << isOnPad )
        {
            if( isOnPad )
                addPad( at( 20, 30 ) );

            PCB_TRACK* stem = addTrack( at( 20, 20 ), at( 20, 30 ) );
            drag( stem, at( 20, 24 ), at( 21, 24 ) );

            BOOST_CHECK_EQUAL( endsAt( at( 20, 20 ) ), 3 );
            BOOST_CHECK( isJoined( at( 20, 20 ), at( 21, 24 ) ) );
            BOOST_CHECK_EQUAL( isJoined( at( 20, 20 ), at( 20, 30 ) ), isOnPad );

            m_board->Delete( stem );
        }
    }
}


BOOST_AUTO_TEST_CASE( AnEndOnAViaStays )
{
    addVia( at( 10, 20 ) );
    addVia( at( 20, 20 ) );
    PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );

    drag( track, at( 14, 20 ), at( 14, 19 ) );

    BOOST_CHECK( isJoined( at( 10, 20 ), at( 14, 19 ) ) );
    BOOST_CHECK( isJoined( at( 14, 19 ), at( 20, 20 ) ) );
}


// A track with rounded corners of 2 mm radius: the corner dragged is an end of an arc, which stays as it is
BOOST_AUTO_TEST_CASE( AnArcBesideTheDraggedCornerStays )
{
    const VECTOR2I arcStart = at( 18, 20 ), arcMid = at( 19.414214, 20.585786 ), arcEnd = at( 20, 22 );

    addPad( at( 10, 20 ) );
    addPad( at( 20, 30 ) );

    // The arc comes after the dragged corner in the segment from one pad and before it in the one to the other, and
    // each segment is laid both ways round, which turns the assembled line round
    for( bool isFirstSegment : { true, false } )
    {
        for( bool isReversed : { false, true } )
        {
            BOOST_TEST_CONTEXT( "first segment: " << isFirstSegment << ", reversed: " << isReversed )
            {
                const VECTOR2I pad = isFirstSegment ? at( 10, 20 ) : at( 20, 30 );
                const VECTOR2I tangent = isFirstSegment ? arcStart : arcEnd;
                const VECTOR2I grab = isFirstSegment ? at( 12, 20 ) : at( 20, 28 );
                const VECTOR2I target = isFirstSegment ? at( 12, 19 ) : at( 21, 28 );

                PCB_TRACK* dragged = isReversed ? addTrack( tangent, pad ) : addTrack( pad, tangent );
                PCB_TRACK* other =
                        isFirstSegment ? addTrack( arcEnd, at( 20, 30 ) ) : addTrack( at( 10, 20 ), arcStart );
                PCB_ARC* arc = addArc( arcStart, arcMid, arcEnd );

                drag( dragged, grab, target );

                BOOST_CHECK_EQUAL( segments().size(), 3 );
                BOOST_CHECK_EQUAL( arcs().size(), 1 );
                BOOST_CHECK( hasArc( arcStart, arcMid, arcEnd ) );
                BOOST_CHECK_EQUAL( endsAt( target ), 2 );
                BOOST_CHECK( isJoined( at( 10, 20 ), target ) );
                BOOST_CHECK( isJoined( target, at( 20, 30 ) ) );

                m_board->Delete( dragged );
                m_board->Delete( other );
                m_board->Delete( arc );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( ASegmentBetweenTwoArcsDragsACornerAndKeepsBoth )
{
    const VECTOR2I leftStart = at( 10, 18 ), leftMid = at( 10.585786, 19.414214 ), leftEnd = at( 12, 20 );
    const VECTOR2I rightStart = at( 18, 20 ), rightMid = at( 19.414214, 20.585786 ), rightEnd = at( 20, 22 );

    addPad( leftStart );
    addPad( rightEnd );
    addArc( leftStart, leftMid, leftEnd );
    addArc( rightStart, rightMid, rightEnd );

    for( double grab : { 13.0, 17.0 } )
    {
        BOOST_TEST_CONTEXT( "grabbed at x = " << grab )
        {
            PCB_TRACK* track = addTrack( leftEnd, rightStart );

            drag( track, at( grab, 20 ), at( grab, 19 ) );

            BOOST_CHECK_EQUAL( arcs().size(), 2 );
            BOOST_CHECK( hasArc( leftStart, leftMid, leftEnd ) );
            BOOST_CHECK( hasArc( rightStart, rightMid, rightEnd ) );
            BOOST_CHECK_EQUAL( endsAt( at( grab, 19 ) ), 2 );
            BOOST_CHECK( isJoined( leftStart, at( grab, 19 ) ) );
            BOOST_CHECK( isJoined( at( grab, 19 ), rightEnd ) );

            m_board->Delete( track );
        }
    }
}


// The board joins copper which overlaps, whether or not an end and an anchor meet
BOOST_AUTO_TEST_CASE( AnEndWhichOnlyOverlapsCopperOfItsNetStays )
{
    // Inside a pad but off its position, and against the side of another track
    addPad( at( 10.3, 20.2 ) );
    addTrack( at( 20.1, 15 ), at( 20.1, 25 ) );
    PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );

    drag( track, at( 14, 20 ), at( 14, 19 ) );

    BOOST_CHECK( isJoined( at( 10, 20 ), at( 14, 19 ) ) );
    BOOST_CHECK( isJoined( at( 14, 19 ), at( 20, 20 ) ) );
}


BOOST_AUTO_TEST_CASE( AnEndWhichOnlyAFilledZoneConnectsStays )
{
    addPad( at( 10, 20 ) );
    ZONE*      zone = addZone( at( 20, 20 ), 1.0, m_net );
    PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );

    drag( track, at( 16, 20 ), at( 16, 19 ) );

    BOOST_CHECK_EQUAL( segments().size(), 2 );
    BOOST_CHECK( isJoined( at( 10, 20 ), at( 16, 19 ) ) );
    BOOST_CHECK( isJoined( at( 16, 19 ), at( 20, 20 ) ) );
    m_board->Delete( zone );
}


BOOST_AUTO_TEST_CASE( AZoneWhichDoesNotConnectAnEndDoesNotHoldIt )
{
    NETINFO_ITEM* other = new NETINFO_ITEM( m_board.get(), wxT( "OTHER" ), 2 );
    m_board->Add( other );
    addPad( at( 10, 20 ) );

    // Of another net, of this net but not filled, and filled somewhere else
    for( int which = 0; which < 3; which++ )
    {
        BOOST_TEST_CONTEXT( "zone " << which )
        {
            ZONE* zone = addZone( which == 2 ? at( 20, 30 ) : at( 20, 20 ), 1.0, which == 0 ? other : m_net );

            if( which == 1 )
                zone->UnFill();

            PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );

            drag( track, at( 16, 20 ), at( 16, 19 ) );

            BOOST_CHECK_EQUAL( segments().size(), 1 );
            BOOST_CHECK( isJoined( at( 10, 20 ), at( 16, 19 ) ) );
            m_board->Delete( track );
            m_board->Delete( zone );
        }
    }
}


// A pad which only a corner in the middle of the track overlaps, and no end of the track
BOOST_AUTO_TEST_CASE( ACornerWhichAloneTouchesAPadStays )
{
    addPad( at( 10, 20 ) );
    addPad( at( 20, 20.6 ) );

    // The segment's other corner held by a pad too, then free
    for( bool isOnPad : { true, false } )
    {
        BOOST_TEST_CONTEXT( "other end on a pad: " << isOnPad )
        {
            if( !isOnPad )
                m_board->Delete( m_pads.front() );

            PCB_TRACK* first = addTrack( at( 10, 20 ), at( 20, 20 ) );
            PCB_TRACK* next = addTrack( at( 20, 20 ), at( 26, 14 ) );

            drag( first, at( 16, 20 ), at( 16, 19 ) );

            BOOST_CHECK_EQUAL( endsAt( at( 20, 20 ) ), 2 );
            BOOST_CHECK( isJoined( at( 20, 20 ), at( 16, 19 ) ) );
            BOOST_CHECK( isJoined( at( 16, 19 ), isOnPad ? at( 10, 20 ) : at( 20, 20 ) ) );
            BOOST_CHECK_EQUAL( segments().size(), isOnPad ? 3u : 2u );

            m_board->Delete( first );
            m_board->Delete( next );
        }
    }
}


// A pad which an end of the track holds too stays connected, so the corner beside it is dragged as before
BOOST_AUTO_TEST_CASE( ACornerOnThePadOfAnEndIsStillDragged )
{
    addPad( at( 20, 20 ) );
    PCB_TRACK* first = addTrack( at( 10, 20 ), at( 19.7, 20 ) );
    addTrack( at( 19.7, 20 ), at( 20, 20 ) );

    drag( first, at( 16, 20 ), at( 16, 19 ) );

    BOOST_CHECK_EQUAL( endsAt( at( 16, 19 ) ), 2 );
    BOOST_CHECK_EQUAL( endsAt( at( 19.7, 20 ) ), 0 );
    BOOST_CHECK( isJoined( at( 16, 19 ), at( 20, 20 ) ) );
}


BOOST_AUTO_TEST_CASE( ATrackWithBothEndsFreeDragsTheEndItDidBefore )
{
    PCB_TRACK* track = addTrack( at( 10, 20 ), at( 20, 20 ) );

    drag( track, at( 14, 20 ), at( 14, 19 ) );

    BOOST_CHECK_EQUAL( segments().size(), 1 );
    BOOST_CHECK( isJoined( at( 14, 19 ), at( 20, 20 ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

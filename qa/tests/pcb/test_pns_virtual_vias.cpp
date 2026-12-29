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
 * @file test_pns_virtual_vias.cpp
 *
 * PNS::NODE::FixupVirtualVias() puts a virtual via where the shove has to treat a joint as one point:
 * where three or more tracks (segments or arcs) meet, and at both ends of a locked track, whichever of a joint's
 * tracks was added first.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <project/net_settings.h>
#include <router/pns_arc.h>
#include <router/pns_joint.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_solid.h>
#include <router/pns_via.h>
#include <settings/settings_manager.h>

#include <geometry/shape_circle.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>
#include <vector>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( mm( aX ), mm( aY ) );
}


/// The net handle of the node-level cases; the node only compares it
PNS::NET_HANDLE testNet()
{
    static int net = 0;
    return &net;
}


constexpr double TRACK_WIDTH_MM = 0.25;
constexpr double CLEARANCE_MM = 0.2;
constexpr double HOLE_CLEARANCE_MM = 0.25; ///< a new board's


std::unique_ptr<PNS::SEGMENT> segment( const VECTOR2I& aStart, const VECTOR2I& aEnd, bool aIsLocked = false )
{
    auto item = std::make_unique<PNS::SEGMENT>( SEG( aStart, aEnd ), testNet() );
    item->SetWidth( mm( TRACK_WIDTH_MM ) );
    item->SetLayer( 0 );

    if( aIsLocked )
        item->Mark( PNS::MK_LOCKED );

    return item;
}


std::unique_ptr<PNS::ARC> arc( const VECTOR2I& aStart, const VECTOR2I& aMid, const VECTOR2I& aEnd,
                               bool aIsLocked = false )
{
    auto item = std::make_unique<PNS::ARC>( SHAPE_ARC( aStart, aMid, aEnd, mm( TRACK_WIDTH_MM ) ), testNet() );
    item->SetLayer( 0 );

    if( aIsLocked )
        item->Mark( PNS::MK_LOCKED );

    return item;
}


int virtualVias( const PNS::NODE& aNode, const VECTOR2I& aPosition )
{
    const PNS::JOINT* joint = aNode.FindJoint( aPosition, 0, testNet() );

    if( !joint )
        return 0;

    return static_cast<int>( std::count_if( joint->LinkList().begin(), joint->LinkList().end(),
                                            []( const PNS::ITEM* aItem )
                                            {
                                                return aItem->IsVirtual();
                                            } ) );
}


/**
 * A chain of three tracks a-b-c-d, the middle one locked (a segment, or an arc), added in every order.  A joint lists
 * its tracks in the order they were added.
 */
void checkLockedMiddle( bool aIsArc )
{
    const VECTOR2I     a = at( 10, 20 ), b = at( 15, 20 ), c = at( 20, 20 ), d = at( 25, 20 );
    std::array<int, 3> order = { 0, 1, 2 };

    do
    {
        BOOST_TEST_CONTEXT( "tracks added in the order " << order[0] << order[1] << order[2] )
        {
            PNS::NODE node;

            for( int which : order )
            {
                if( which == 0 )
                    node.Add( segment( a, b ) );
                else if( which == 2 )
                    node.Add( segment( c, d ) );
                else if( aIsArc )
                    node.Add( arc( b, at( 17.5, 19 ), c, true ) );
                else
                    node.Add( segment( b, c, true ) );
            }

            node.FixupVirtualVias();

            BOOST_CHECK_GE( virtualVias( node, b ), 1 );
            BOOST_CHECK_GE( virtualVias( node, c ), 1 );
            BOOST_CHECK_EQUAL( virtualVias( node, a ), 0 );
            BOOST_CHECK_EQUAL( virtualVias( node, d ), 0 );
        }
    } while( std::next_permutation( order.begin(), order.end() ) );
}


/**
 * Net A is a T of three tracks from pads at (10,20), (30,20) and (20,30), meeting at (20,20); the stem is straight or
 * an arc.  Net B is a track between two pads above it, whose middle segment along y = 18 is dragged down into the
 * junction.
 */
struct T_JUNCTION_FIXTURE
{
    explicit T_JUNCTION_FIXTURE( bool aIsArcStem, double aLeftWidth = TRACK_WIDTH_MM, bool aIsStemLocked = false,
                                 double aHoleClearance = HOLE_CLEARANCE_MM ) :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( CLEARANCE_MM ) );

        bds.m_HoleClearance = mm( aHoleClearance );

        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "pns_virtual_vias.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );

        m_netA = new NETINFO_ITEM( &m_board, wxS( "A" ), 1 );
        m_board.Add( m_netA );
        m_netB = new NETINFO_ITEM( &m_board, wxS( "B" ), 2 );
        m_board.Add( m_netB );

        for( const VECTOR2I& position : padsA() )
            addPad( position, m_netA );

        for( const VECTOR2I& position : { at( 12, 16 ), at( 28, 16 ) } )
            addPad( position, m_netB );

        m_leftTrack = addTrack( at( 10, 20 ), junction(), m_netA );
        m_leftTrack->SetWidth( mm( aLeftWidth ) );
        addTrack( junction(), at( 30, 20 ), m_netA );

        if( aIsArcStem )
        {
            PCB_ARC* stem = new PCB_ARC( &m_board );
            stem->SetMid( at( 21, 25 ) );
            place( stem, junction(), at( 20, 30 ), m_netA );
        }
        else
        {
            addTrack( junction(), at( 20, 30 ), m_netA )->SetLocked( aIsStemLocked );
        }

        addTrack( at( 12, 16 ), at( 14, 18 ), m_netB );
        m_dragged = addTrack( at( 14, 18 ), at( 26, 18 ), m_netB );
        addTrack( at( 26, 18 ), at( 28, 16 ), m_netB );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_settings.SetMode( PNS::RM_Shove );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~T_JUNCTION_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    static VECTOR2I junction() { return at( 20, 20 ); }

    static std::vector<VECTOR2I> padsA() { return { at( 10, 20 ), at( 30, 20 ), at( 20, 30 ) }; }

    void addPad( const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
        pad->SetSize( F_Cu, VECTOR2I( mm( 0.6 ), mm( 0.6 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
    }

    void place( PCB_TRACK* aTrack, const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        aTrack->SetStart( aStart );
        aTrack->SetEnd( aEnd );
        aTrack->SetWidth( mm( TRACK_WIDTH_MM ) );
        aTrack->SetLayer( F_Cu );
        aTrack->SetNet( aNet );
        m_board.Add( aTrack );
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        place( track, aStart, aEnd, aNet );
        return track;
    }

    /// The two ends of every track of a net in the router's world, segments and arcs
    std::vector<std::pair<VECTOR2I, VECTOR2I>> ends( NETINFO_ITEM* aNet ) const
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
        std::vector<std::pair<VECTOR2I, VECTOR2I>> result;

        for( PNS::ITEM* item : items )
        {
            PNS::LINKED_ITEM* linked = static_cast<PNS::LINKED_ITEM*>( item );
            result.emplace_back( linked->Anchor( 0 ), linked->Anchor( 1 ) );
        }

        return result;
    }

    void setShoveVias( bool aDoesShove ) { m_settings.SetShoveVias( aDoesShove ); }

    void drag( const VECTOR2I& aTarget )
    {
        PNS::ITEM_SET items;
        items.Add( m_router.GetWorld()->FindItemByParent( m_dragged ) );

        const VECTOR2I grab = at( 20, 18 );

        BOOST_REQUIRE( m_router.StartDragging( grab, items, PNS::DM_ANY ) );

        // In steps of 0.1 mm, as a person drags
        const int steps = ( aTarget - grab ).EuclideanNorm() / mm( 0.1 );

        for( int step = 1; step <= steps; step++ )
            m_router.Move( grab + ( aTarget - grab ) * step / steps, nullptr );

        m_router.FixRoute( aTarget, nullptr, false, false );

        if( m_router.RoutingInProgress() )
            m_router.StopRouting();
    }

    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    wxFileName            m_rulesFile;
    PNS_KICAD_IFACE_BASE  m_iface;
    PNS::ROUTING_SETTINGS m_settings;
    PNS::ROUTER           m_router;
    NETINFO_ITEM*         m_netA = nullptr;
    NETINFO_ITEM*         m_netB = nullptr;
    PCB_TRACK*            m_dragged = nullptr;
    PCB_TRACK*            m_leftTrack = nullptr;
};


/**
 * Drag net B down towards y = 19.9, onto where the junction is, and check that the junction gives way as one point:
 * net B gets at least to y = 19.8, and net A is still one tree, in which its pads have one track each, every other
 * point joins two tracks except one that joins three, clear of net B, and every track is reachable from every other.
 */
void checkShovedJunction( bool aIsArcStem )
{
    T_JUNCTION_FIXTURE fixture( aIsArcStem );

    BOOST_REQUIRE_EQUAL( fixture.ends( fixture.m_netA ).size(), 3u );
    fixture.drag( at( 20, 19.9 ) );

    // The dragged segment is net B's lowest horizontal one
    int draggedY = 0;

    for( const auto& [start, end] : fixture.ends( fixture.m_netB ) )
    {
        if( start.y == end.y )
            draggedY = std::max( draggedY, start.y );
    }

    BOOST_CHECK_GE( draggedY, mm( 19.8 ) );

    const auto                                         netA = fixture.ends( fixture.m_netA );
    std::map<std::pair<int, int>, std::vector<size_t>> points;

    for( size_t ii = 0; ii < netA.size(); ii++ )
    {
        points[{ netA[ii].first.x, netA[ii].first.y }].push_back( ii );
        points[{ netA[ii].second.x, netA[ii].second.y }].push_back( ii );
    }

    for( const VECTOR2I& pad : T_JUNCTION_FIXTURE::padsA() )
        BOOST_CHECK_EQUAL( ( points[{ pad.x, pad.y }].size() ), 1u );

    int junctionCount = 0;

    for( const auto& [point, tracks] : points )
    {
        const bool isPad = tracks.size() == 1;

        if( tracks.size() == 3 )
        {
            junctionCount++;
            // Half of each track's width, and the clearance between them
            BOOST_CHECK_GE( point.second - draggedY, mm( TRACK_WIDTH_MM + CLEARANCE_MM ) );
        }
        else
        {
            BOOST_CHECK_MESSAGE( isPad || tracks.size() == 2, "a point joins " << tracks.size() << " tracks" );
        }
    }

    BOOST_CHECK_EQUAL( junctionCount, 1 );

    std::set<size_t>    reached = { 0 };
    std::vector<size_t> pending = { 0 };

    while( !pending.empty() )
    {
        const size_t current = pending.back();
        pending.pop_back();

        for( const VECTOR2I& end : { netA[current].first, netA[current].second } )
        {
            for( size_t next : points[{ end.x, end.y }] )
            {
                if( reached.insert( next ).second )
                    pending.push_back( next );
            }
        }
    }

    BOOST_CHECK_EQUAL( reached.size(), netA.size() );
}


/**
 * Net A keeps all three pads on one tree, with no loose end.
 */
void checkWhole( const T_JUNCTION_FIXTURE& aFixture )
{
    std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> neighbors;

    for( const auto& [start, end] : aFixture.ends( aFixture.m_netA ) )
    {
        neighbors[{ start.x, start.y }].emplace_back( end.x, end.y );
        neighbors[{ end.x, end.y }].emplace_back( start.x, start.y );
    }

    std::set<std::pair<int, int>> pads;

    for( const VECTOR2I& pad : T_JUNCTION_FIXTURE::padsA() )
        pads.insert( { pad.x, pad.y } );

    for( const auto& [point, others] : neighbors )
        BOOST_CHECK_MESSAGE( others.size() > 1 || pads.count( point ),
                             "a track ends loose at " << point.first << "," << point.second );

    std::set<std::pair<int, int>>    reached = { *pads.begin() };
    std::vector<std::pair<int, int>> pending = { *pads.begin() };

    while( !pending.empty() )
    {
        const std::pair<int, int> current = pending.back();
        pending.pop_back();

        for( const std::pair<int, int>& next : neighbors[current] )
        {
            if( reached.insert( next ).second )
                pending.push_back( next );
        }
    }

    for( const std::pair<int, int>& pad : pads )
        BOOST_CHECK_MESSAGE( reached.count( pad ), "the pad at " << pad.first << "," << pad.second << " is cut off" );
}


/**
 * Grab the T's left track at the junction and drag it up and to the right: the junction goes along, and net A keeps
 * all three pads on one tree with no loose end.
 */
void checkDraggedJunction( PNS::PNS_MODE aMode, int aDragMode )
{
    T_JUNCTION_FIXTURE fixture( false );
    fixture.m_settings.SetMode( aMode );

    PNS::ITEM_SET items;
    items.Add( fixture.m_router.GetWorld()->FindItemByParent( fixture.m_leftTrack ) );

    const VECTOR2I grab = T_JUNCTION_FIXTURE::junction(), target = at( 21, 19 );

    BOOST_REQUIRE( fixture.m_router.StartDragging( grab, items, aDragMode ) );
    fixture.m_router.Move( target, nullptr );
    fixture.m_router.FixRoute( target, nullptr, false, false );

    if( fixture.m_router.RoutingInProgress() )
        fixture.m_router.StopRouting();

    checkWhole( fixture );

    std::set<std::pair<int, int>> pointsOfA;

    for( const auto& [first, second] : fixture.ends( fixture.m_netA ) )
    {
        pointsOfA.insert( { first.x, first.y } );
        pointsOfA.insert( { second.x, second.y } );
    }

    const std::pair<int, int> dragged( target.x, target.y );

    BOOST_CHECK_MESSAGE( pointsOfA.count( dragged ), "nothing was dragged to the target" );
}


/**
 * Drag net B down to y = aTarget, past the junction: B goes there, the junction giving way, and net A stays whole and
 * clear of it.
 */
void checkPushedJunction( T_JUNCTION_FIXTURE& aFixture, double aTarget )
{
    aFixture.drag( at( 20, aTarget ) );

    int draggedY = 0;

    for( const auto& [start, end] : aFixture.ends( aFixture.m_netB ) )
    {
        if( start.y == end.y )
            draggedY = std::max( draggedY, start.y );
    }

    BOOST_CHECK_LE( std::abs( draggedY - mm( aTarget ) ), 1000 );

    checkWhole( aFixture );

    // Half of each track's width, and the clearance between them, less a micrometer of rounding
    for( const auto& [startA, endA] : aFixture.ends( aFixture.m_netA ) )
    {
        for( const auto& [startB, endB] : aFixture.ends( aFixture.m_netB ) )
        {
            BOOST_CHECK_GE( SEG( startA, endA ).Distance( SEG( startB, endB ) ),
                            mm( TRACK_WIDTH_MM + CLEARANCE_MM ) - 1000 );
        }
    }
}


/**
 * Push equal and unequal T junctions, from short of them to well past them.
 */
void checkPushes( bool aDoesShoveVias )
{
    for( double width : { TRACK_WIDTH_MM, 0.3 } )
    {
        for( double target : { 19.4, 19.9, 20.5, 21.0, 22.0 } )
        {
            BOOST_TEST_CONTEXT( "left track " << width << " mm wide, pushed to y = " << target )
            {
                T_JUNCTION_FIXTURE fixture( false, width );
                fixture.setShoveVias( aDoesShoveVias );
                checkPushedJunction( fixture, target );
            }
        }
    }
}


/**
 * With the T's stem locked, which the pushing line never meets, a push into the junction moves neither it nor the
 * junction, and net B keeps clear.
 */
void checkLockedJunction( bool aDoesShoveVias )
{
    T_JUNCTION_FIXTURE fixture( false, TRACK_WIDTH_MM, true );
    fixture.setShoveVias( aDoesShoveVias );
    fixture.drag( at( 20, 19.9 ) );

    const auto netA = fixture.ends( fixture.m_netA );
    const auto locked = std::make_pair( T_JUNCTION_FIXTURE::junction(), at( 20, 30 ) );

    BOOST_CHECK_MESSAGE( std::count( netA.begin(), netA.end(), locked ) == 1, "the locked stem moved" );
    checkWhole( fixture );

    for( const auto& [startA, endA] : netA )
    {
        for( const auto& [startB, endB] : fixture.ends( fixture.m_netB ) )
        {
            BOOST_CHECK_GE( SEG( startA, endA ).Distance( SEG( startB, endB ) ),
                            mm( TRACK_WIDTH_MM + CLEARANCE_MM ) - 1000 );
        }
    }
}
/**
 * A shoved T has no hole, whatever the board's hole clearance: net B pushed past it leaves the junction at copper
 * clearance, where a push that far needs it, and no further.
 */
void checkPushedJunctionHasNoHole( double aHoleClearance, double aLeftWidth, double aTarget )
{
    T_JUNCTION_FIXTURE fixture( false, aLeftWidth, false, aHoleClearance );
    checkPushedJunction( fixture, aTarget );

    std::map<std::pair<int, int>, int> tracksAt;

    for( const auto& [start, end] : fixture.ends( fixture.m_netA ) )
    {
        tracksAt[{ start.x, start.y }]++;
        tracksAt[{ end.x, end.y }]++;
    }

    int junctionCount = 0;

    for( const auto& [point, count] : tracksAt )
    {
        if( count != 3 )
            continue;

        junctionCount++;
        // Half of the wider track and of net B's, and the copper clearance, to within a micrometer
        const int expected = mm( ( aLeftWidth + TRACK_WIDTH_MM ) / 2 + CLEARANCE_MM );
        BOOST_CHECK_LE( std::abs( point.second - mm( aTarget ) - expected ), 1000 );
    }

    BOOST_CHECK_EQUAL( junctionCount, 1 );
}
} // namespace


BOOST_AUTO_TEST_SUITE( PnsVirtualVias )


BOOST_AUTO_TEST_CASE( AShovedTJunctionStaysOnePoint )
{
    checkShovedJunction( false );
}


BOOST_AUTO_TEST_CASE( AShovedTJunctionWithAnArcStaysOnePoint )
{
    checkShovedJunction( true );
}


BOOST_AUTO_TEST_CASE( ATJunctionGivesWayToAPushAsFarAsItGoes )
{
    checkPushes( true );
}


BOOST_AUTO_TEST_CASE( ShoveViasOffLeavesATJunctionFreeToGiveWay )
{
    checkPushes( false );
}


BOOST_AUTO_TEST_CASE( ALockedTJunctionHoldsAgainstAPush )
{
    checkLockedJunction( true );
    checkLockedJunction( false );
}


BOOST_AUTO_TEST_CASE( AShovedTJunctionHasNoHole )
{
    for( double holeClearance : { HOLE_CLEARANCE_MM, 0.5 } )
    {
        for( double width : { TRACK_WIDTH_MM, 0.3 } )
        {
            for( double target : { 20.5, 22.0 } )
            {
                BOOST_TEST_CONTEXT( "hole clearance " << holeClearance << ", left track " << width
                                                      << " mm wide, pushed to y = " << target )
                {
                    checkPushedJunctionHasNoHole( holeClearance, width, target );
                }
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( ADraggedTJunctionKeepsItsNet )
{
    const std::pair<PNS::PNS_MODE, int> modes[] = { { PNS::RM_Shove, PNS::DM_ANY },
                                                    { PNS::RM_Walkaround, PNS::DM_ANY },
                                                    { PNS::RM_MarkObstacles, PNS::DM_ANY },
                                                    { PNS::RM_Shove, PNS::DM_ANY | PNS::DM_FREE_ANGLE } };

    for( const auto& [mode, dragMode] : modes )
    {
        BOOST_TEST_CONTEXT( "router mode " << mode << ", drag mode " << dragMode )
        {
            checkDraggedJunction( mode, dragMode );
        }
    }
}


BOOST_AUTO_TEST_CASE( ALockedSegmentKeepsItsLockInAnyOrder )
{
    checkLockedMiddle( false );
}


BOOST_AUTO_TEST_CASE( ALockedArcKeepsItsLockInAnyOrder )
{
    checkLockedMiddle( true );
}


BOOST_AUTO_TEST_CASE( AJointOfThreeTracksGetsOneVirtualVia )
{
    const VECTOR2I joint = at( 20, 20 );

    for( bool isArc : { false, true } )
    {
        BOOST_TEST_CONTEXT( ( isArc ? "one arc" : "segments only" ) )
        {
            PNS::NODE node;
            node.Add( segment( at( 10, 20 ), joint ) );
            node.Add( segment( joint, at( 30, 20 ) ) );

            if( isArc )
                node.Add( arc( joint, at( 21, 25 ), at( 20, 30 ) ) );
            else
                node.Add( segment( joint, at( 20, 30 ) ) );

            node.FixupVirtualVias();

            BOOST_CHECK_EQUAL( virtualVias( node, joint ), 1 );
            BOOST_CHECK_EQUAL( virtualVias( node, at( 10, 20 ) ), 0 );
        }
    }
}


BOOST_AUTO_TEST_CASE( AJointOfTwoTracksOrOneWithAViaOrPadGetsNone )
{
    const VECTOR2I joint = at( 20, 20 );

    {
        PNS::NODE node;
        node.Add( segment( at( 10, 20 ), joint ) );
        node.Add( arc( joint, at( 21, 25 ), at( 20, 30 ) ) );
        node.FixupVirtualVias();

        BOOST_CHECK_EQUAL( virtualVias( node, joint ), 0 );
    }

    for( bool isPad : { false, true } )
    {
        BOOST_TEST_CONTEXT( ( isPad ? "with a pad" : "with a via" ) )
        {
            PNS::NODE node;
            node.Add( segment( at( 10, 20 ), joint ) );
            node.Add( segment( joint, at( 30, 20 ) ) );
            node.Add( segment( joint, at( 20, 30 ) ) );

            if( isPad )
            {
                auto pad = std::make_unique<PNS::SOLID>();
                pad->SetNet( testNet() );
                pad->SetLayer( 0 );
                pad->SetPos( joint );
                pad->SetShape( new SHAPE_CIRCLE( CIRCLE( joint, mm( 0.3 ) ) ) );
                node.Add( std::move( pad ) );
            }
            else
            {
                auto via =
                        std::make_unique<PNS::VIA>( joint, PNS_LAYER_RANGE( 0, 1 ), mm( 0.6 ), mm( 0.3 ), testNet() );
                node.Add( std::move( via ) );
            }

            node.FixupVirtualVias();

            BOOST_CHECK_EQUAL( virtualVias( node, joint ), 0 );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

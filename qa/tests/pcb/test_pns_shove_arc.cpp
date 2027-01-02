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
 * @file test_pns_shove_arc.cpp
 *
 * A track which the shove pushes does not end inside the clearance of another net's arc (#1127): the arc is shoved
 * out of its way, or the move is refused.  A locked arc stays where it is, and the track goes round it (#1309).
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
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_topology.h>
#include <router/pns_utils.h>
#include <settings/settings_manager.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <array>
#include <memory>
#include <set>
#include <vector>


namespace
{
VECTOR2I at( double aX, double aY )
{
    return VECTOR2I( pcbIUScale.mmToIU( aX ), pcbIUScale.mmToIU( aY ) );
}


constexpr double TRACK_WIDTH_MM = 0.25;
constexpr double CLEARANCE_MM = 0.2;


/**
 * Three nets, each from pad to pad.  The middle segment of net A's track, along y = 18, is dragged down.  Net B's
 * straight track along y = 19 is in its way, and below that the top of net C's track, an arc, reaches y = 20.
 * With @a aIsArcLocked net C is the arc alone, locked, with both ends loose, so that net B has a way round it.  Its
 * top stays at y = 20; @a aHalfSpan is how far to each side its ends are.  With
 * @a aIsSBend too, two small locked arcs from (20.2, 20) to (19.8, 20.4) stand in its place.  With @a aLockedRun
 * net C is instead the locked straight tracks between those points, with both ends loose, and the locked arcs of
 * @a aRunArcs, each from its start through its middle to its end.
 */
struct SHOVE_INTO_ARC_FIXTURE
{
    explicit SHOVE_INTO_ARC_FIXTURE( bool aIsArcLocked = false, PNS::PNS_MODE aMode = PNS::RM_Shove,
                                     bool aIsSBend = false, double aHalfSpan = 2,
                                     const std::vector<VECTOR2I>&                aLockedRun = {},
                                     const std::vector<std::array<VECTOR2I, 3>>& aRunArcs = {} ) :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        if( !bds.m_NetSettings )
            bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        bds.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( CLEARANCE_MM ) );

        // A name of its own, so that two runs of the suite at once do not share the file
        const wxString reserved = wxFileName::CreateTempFileName( wxS( "kictium-1127-" ) );
        m_rulesFile = wxFileName( reserved );
        m_rulesFile.SetExt( wxS( "kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );
            BOOST_REQUIRE( file.IsOpened() );
            file.Write( wxS( "(version 1)\n" ) );
        }

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( m_rulesFile );
        wxRemoveFile( reserved );

        for( int code = 1; code <= 3; code++ )
        {
            m_nets.push_back( new NETINFO_ITEM( &m_board, wxString::Format( wxS( "N%d" ), code ), code ) );
            m_board.Add( m_nets.back() );
        }

        for( const VECTOR2I& position : { at( 12, 14 ), at( 28, 14 ) } )
            addPad( position, m_nets[0] );

        addTrack( at( 12, 14 ), at( 16, 18 ), m_nets[0] );
        m_dragged = addTrack( at( 16, 18 ), at( 24, 18 ), m_nets[0] );
        addTrack( at( 24, 18 ), at( 28, 14 ), m_nets[0] );

        for( const VECTOR2I& position : { at( 8, 19 ), at( 32, 19 ) } )
            addPad( position, m_nets[1] );

        m_middle = addTrack( at( 8, 19 ), at( 32, 19 ), m_nets[1] );

        if( !aLockedRun.empty() )
        {
            for( size_t i = 1; i < aLockedRun.size(); i++ )
            {
                PCB_TRACK* track = addTrack( aLockedRun[i - 1], aLockedRun[i], m_nets[2] );
                track->SetLocked( true );
                m_lockedTracks.push_back( track );
            }

            for( const std::array<VECTOR2I, 3>& arc : aRunArcs )
                addLockedArc( arc[0], arc[1], arc[2] );
        }
        else if( aIsArcLocked && aIsSBend )
        {
            addLockedArc( at( 20.2, 20 ), at( 20.1414, 20.1414 ), at( 20, 20.2 ) );
            addLockedArc( at( 20, 20.2 ), at( 19.8586, 20.2586 ), at( 19.8, 20.4 ) );
        }
        else if( aIsArcLocked )
        {
            addLockedArc( at( 20 - aHalfSpan, 20 + aHalfSpan / 2 ), at( 20, 20 ),
                          at( 20 + aHalfSpan, 20 + aHalfSpan / 2 ) );
        }
        else
        {
            PCB_ARC* arc = new PCB_ARC( &m_board );
            arc->SetMid( at( 20, 20 ) );
            place( arc, at( 18, 21 ), at( 22, 21 ), m_nets[2] );

            for( const VECTOR2I& position : { at( 12, 24 ), at( 28, 24 ) } )
                addPad( position, m_nets[2] );

            addTrack( at( 12, 24 ), at( 18, 21 ), m_nets[2] );
            addTrack( at( 22, 21 ), at( 28, 24 ), m_nets[2] );
        }

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_settings.SetMode( aMode );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
    }

    ~SHOVE_INTO_ARC_FIXTURE()
    {
        if( m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    void addPad( const VECTOR2I& aPosition, NETINFO_ITEM* aNet )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
        pad->SetSize( F_Cu, at( 0.6, 0.6 ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
    }

    void place( PCB_TRACK* aTrack, const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        aTrack->SetStart( aStart );
        aTrack->SetEnd( aEnd );
        aTrack->SetWidth( pcbIUScale.mmToIU( TRACK_WIDTH_MM ) );
        aTrack->SetLayer( F_Cu );
        aTrack->SetNet( aNet );
        m_board.Add( aTrack );
    }

    /// A locked arc of net C
    void addLockedArc( const VECTOR2I& aStart, const VECTOR2I& aMid, const VECTOR2I& aEnd )
    {
        PCB_ARC* arc = new PCB_ARC( &m_board );
        arc->SetMid( aMid );
        place( arc, aStart, aEnd, m_nets[2] );
        arc->SetLocked( true );
        m_lockedArcs.push_back( arc );
    }

    PCB_TRACK* addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        place( track, aStart, aEnd, aNet );
        return track;
    }

    /// Drags net A's middle segment down to a height and puts it there; false if the router refused
    bool dragTo( double aY ) { return dragTo( m_dragged, 18, aY ); }

    /// Drags a horizontal track, taken hold of at x = 20, down to a height
    bool dragTo( const PCB_TRACK* aTrack, double aFromY, double aY )
    {
        PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( aTrack );
        BOOST_REQUIRE( segment );

        PNS::ITEM_SET items;
        items.Add( segment );
        BOOST_REQUIRE( m_router.StartDragging( at( 20, aFromY ), items, PNS::DM_ANY ) );

        bool moved = m_router.Move( at( 20, aY ), nullptr );

        if( moved )
            moved = m_router.FixRoute( at( 20, aY ), nullptr, false, false );

        m_router.StopRouting();
        return moved;
    }

    /// Whether the locked arcs are all that net C has, where they were laid
    bool areLockedArcsInPlace() const
    {
        std::set<PNS::ITEM*> found;
        m_router.GetWorld()->AllItemsInNet( m_nets[2], found, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );

        if( found.size() != m_lockedArcs.size() + m_lockedTracks.size() )
            return false;

        return std::ranges::all_of( m_lockedArcs,
                                    [&]( const PCB_ARC* aArc )
                                    {
                                        return std::ranges::any_of(
                                                found,
                                                [&]( const PNS::ITEM* aItem )
                                                {
                                                    if( aItem->Kind() != PNS::ITEM::ARC_T )
                                                        return false;

                                                    const SHAPE_ARC& arc =
                                                            static_cast<const PNS::ARC*>( aItem )->CArc();

                                                    return arc.GetP0() == aArc->GetStart()
                                                           && arc.GetArcMid() == aArc->GetMid()
                                                           && arc.GetP1() == aArc->GetEnd();
                                                } );
                                    } );
    }

    /// Whether the locked straight tracks are all that net C has, where they were laid
    bool areLockedTracksInPlace() const
    {
        std::set<PNS::ITEM*> found;
        m_router.GetWorld()->AllItemsInNet( m_nets[2], found, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );

        if( found.size() != m_lockedArcs.size() + m_lockedTracks.size() )
            return false;

        return std::ranges::all_of( m_lockedTracks,
                                    [&]( const PCB_TRACK* aTrack )
                                    {
                                        return std::ranges::any_of(
                                                found,
                                                [&]( const PNS::ITEM* aItem )
                                                {
                                                    if( aItem->Kind() != PNS::ITEM::SEGMENT_T )
                                                        return false;

                                                    const SEG& seg = static_cast<const PNS::SEGMENT*>( aItem )->Seg();

                                                    return seg.A == aTrack->GetStart() && seg.B == aTrack->GetEnd();
                                                } );
                                    } );
    }

    /// Tracks of different nets closer than the clearance, in the router's world
    int violations() const
    {
        std::vector<std::vector<PNS::ITEM*>> items;

        for( NETINFO_ITEM* net : m_nets )
        {
            std::set<PNS::ITEM*> found;
            m_router.GetWorld()->AllItemsInNet( net, found, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
            items.emplace_back( found.begin(), found.end() );
        }

        // The hulls are polygons, so a push may leave a few nanometers less than the clearance
        const int required = pcbIUScale.mmToIU( CLEARANCE_MM ) - 100;
        int       count = 0;

        for( size_t first = 0; first < items.size(); first++ )
        {
            for( size_t second = first + 1; second < items.size(); second++ )
            {
                for( const PNS::ITEM* a : items[first] )
                {
                    for( const PNS::ITEM* b : items[second] )
                    {
                        if( a->Shape( 0 )->Collide( b->Shape( 0 ), required ) )
                            count++;
                    }
                }
            }
        }

        return count;
    }

    BOARD                      m_board;
    std::vector<NETINFO_ITEM*> m_nets;
    PCB_TRACK*                 m_dragged = nullptr; ///< net A's middle segment
    PCB_TRACK*                 m_middle = nullptr;  ///< net B's track
    std::vector<PCB_ARC*>      m_lockedArcs;
    std::vector<PCB_TRACK*>    m_lockedTracks;
    wxFileName                 m_rulesFile;
    PNS_KICAD_IFACE_BASE       m_iface;
    PNS::ROUTING_SETTINGS      m_settings;
    PNS::ROUTER                m_router;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PNSShoveArc )


BOOST_AUTO_TEST_CASE( APushedTrackDoesNotEndInsideAnArcsClearance )
{
    for( double y : { 18.4, 18.8, 19.2, 19.4, 19.6, 19.8, 20.2, 20.6 } )
    {
        BOOST_TEST_CONTEXT( "dragged to y = " << y )
        {
            SHOVE_INTO_ARC_FIXTURE fixture;
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( y ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
        }
    }
}


/// The walk takes a line round this hull and then asks for the true clearance, so the hull must not cut inside it
BOOST_AUTO_TEST_CASE( AnArcsHullKeepsTheClearanceOnBothSides )
{
    const int width = pcbIUScale.mmToIU( TRACK_WIDTH_MM );
    const int clearance = pcbIUScale.mmToIU( CLEARANCE_MM );
    const int required = clearance + width; // between the center lines of two tracks of this width

    for( double radius : { 0.5, 2.5, 10.0, 50.0 } )
    {
        for( double angle : { 30.0, 90.0, 106.0, 170.0, 270.0 } )
        {
            BOOST_TEST_CONTEXT( "radius " << radius << " mm, " << angle << " degrees" )
            {
                const SHAPE_ARC arc( at( 20, 20 ), at( 20 + radius, 20 ), EDA_ANGLE( angle, DEGREES_T ), width );

                // Curled until the caps of its two ends meet, an arc gets a hull which crosses itself: not this test's
                if( arc.GetChord().Length() < 2 * required )
                    continue;

                const SHAPE_LINE_CHAIN hull = PNS::ArcHull( arc, clearance, width );
                double                 nearest = required;

                for( int i = 0; i < hull.SegmentCount(); i++ )
                {
                    const SEG edge = hull.CSegment( i );

                    for( int step = 0; step <= 100; step++ )
                    {
                        const VECTOR2I point = edge.A + ( edge.B - edge.A ) * step / 100;

                        nearest = std::min( nearest, ( point - arc.NearestPoint( point ) ).EuclideanNorm() * 1.0 );
                    }
                }

                // A few nanometers of rounding are what the walk's collision search allows
                BOOST_CHECK_GE( nearest, required - 5 );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( APushedTrackGoesRoundALockedArc )
{
    for( double y : { 19.2, 19.4, 19.6, 19.8, 20.2, 20.4, 20.6, 20.8 } )
    {
        BOOST_TEST_CONTEXT( "dragged to y = " << y )
        {
            SHOVE_INTO_ARC_FIXTURE fixture( true );
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( y ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
            BOOST_CHECK( fixture.areLockedArcsInPlace() );
        }
    }
}


/// The pushed track runs through the centers of the arc's two ends, where a push has no direction
BOOST_AUTO_TEST_CASE( APushedTrackGoesRoundALockedArcItRunsThrough )
{
    for( double halfSpan : { 0.4, 0.8 } )
    {
        BOOST_TEST_CONTEXT( "arc ends " << 2 * halfSpan << " mm apart" )
        {
            SHOVE_INTO_ARC_FIXTURE fixture( true, PNS::RM_Shove, false, halfSpan );
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( 20 + halfSpan / 2 ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
            BOOST_CHECK( fixture.areLockedArcsInPlace() );
        }
    }
}


BOOST_AUTO_TEST_CASE( ADraggedTrackWalksRoundALockedArc )
{
    for( double y : { 19.8, 20.0, 20.2 } )
    {
        BOOST_TEST_CONTEXT( "dragged to y = " << y )
        {
            SHOVE_INTO_ARC_FIXTURE fixture( true, PNS::RM_Walkaround );
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( fixture.m_middle, 19, y ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
            BOOST_CHECK( fixture.areLockedArcsInPlace() );
        }
    }
}


/// Each arc has a virtual via at each end: the walk must take all of them for one obstacle
BOOST_AUTO_TEST_CASE( APushedTrackGoesRoundTwoLockedArcs )
{
    for( double y : { 19.8, 20.2 } )
    {
        BOOST_TEST_CONTEXT( "dragged to y = " << y )
        {
            SHOVE_INTO_ARC_FIXTURE fixture( true, PNS::RM_Shove, true );
            BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

            BOOST_CHECK( fixture.dragTo( y ) );
            BOOST_CHECK_EQUAL( fixture.violations(), 0 );
            BOOST_CHECK( fixture.areLockedArcsInPlace() );
        }
    }
}


/// The tracks of a locked run are of one net, which keeps no clearance to itself, and the walk takes them one at a time
BOOST_AUTO_TEST_CASE( APushedTrackGoesRoundALockedRunOfStraights )
{
    // A bend, the same bend cut into short pieces whose hulls lie in each other, and a meander with a narrow notch
    const std::vector<std::vector<VECTOR2I>> runs = {
        { at( 18, 21 ), at( 19, 20 ), at( 21, 20 ), at( 22, 21 ) },
        { at( 18, 21 ), at( 19, 20 ), at( 19.3, 20 ), at( 19.6, 20 ), at( 19.9, 20 ), at( 20.2, 20 ), at( 20.5, 20 ),
          at( 20.8, 20 ), at( 21, 20 ), at( 22, 21 ) },
        { at( 19, 21 ), at( 19, 20 ), at( 19.6, 20 ), at( 19.6, 20.6 ), at( 20.4, 20.6 ), at( 20.4, 20 ), at( 21, 20 ),
          at( 21, 21 ) }
    };

    for( size_t run = 0; run < runs.size(); run++ )
    {
        for( double y : { 19.4, 19.6, 19.8, 20.2, 20.4, 20.8 } )
        {
            BOOST_TEST_CONTEXT( "run " << run << ", dragged to y = " << y )
            {
                SHOVE_INTO_ARC_FIXTURE fixture( true, PNS::RM_Shove, false, 2, runs[run] );
                BOOST_REQUIRE_EQUAL( fixture.violations(), 0 );

                BOOST_CHECK( fixture.dragTo( y ) );
                BOOST_CHECK_EQUAL( fixture.violations(), 0 );
                BOOST_CHECK( fixture.areLockedTracksInPlace() );
            }
        }
    }
}


/// Two locked arcs joined by a short locked straight: a line which runs into the far arc alone needs both of them in the
/// obstacle, as the straight between is what joins them
BOOST_AUTO_TEST_CASE( ALockedRunIsFollowedThroughWhatTheLineMisses )
{
    const std::vector<VECTOR2I>                straight = { at( 19.9, 20.6 ), at( 20.1, 20.6 ) };
    const std::vector<std::array<VECTOR2I, 3>> arcs = { { at( 18, 21 ), at( 19, 20 ), at( 19.9, 20.6 ) },
                                                        { at( 20.1, 20.6 ), at( 21, 20 ), at( 22, 21 ) } };

    SHOVE_INTO_ARC_FIXTURE fixture( true, PNS::RM_Shove, false, 2, straight, arcs );
    PNS::NODE*             world = fixture.m_router.GetWorld();

    PNS::ITEM* nearArc = world->FindItemByParent( fixture.m_lockedArcs[0] );
    PNS::ITEM* between = world->FindItemByParent( fixture.m_lockedTracks[0] );
    PNS::ITEM* farArc = world->FindItemByParent( fixture.m_lockedArcs[1] );

    BOOST_REQUIRE( nearArc && between && farArc );

    // A track of net B across a part of the run: what the walk has not yet taken in of it
    auto hitBy = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        PNS::LINE        line;
        SHAPE_LINE_CHAIN chain;

        chain.Append( aStart );
        chain.Append( aEnd );
        line.SetShape( chain );
        line.SetWidth( pcbIUScale.mmToIU( TRACK_WIDTH_MM ) );
        line.SetNet( world->FindItemByParent( fixture.m_middle )->Net() );
        line.SetLayers( nearArc->Layers() );

        return PNS::TOPOLOGY( world ).LockedRunHits( { nearArc }, line, PNS::COLLISION_SEARCH_OPTIONS() );
    };

    BOOST_CHECK( hitBy( at( 21, 19.7 ), at( 21, 20.3 ) ) == ( std::vector<PNS::ITEM*>{ between, farArc } ) );
    BOOST_CHECK( hitBy( at( 23, 19.7 ), at( 23, 20.3 ) ).empty() );

    // Across the straight the search stops at what is hit: the straight and the virtual vias of its near end
    const std::vector<PNS::ITEM*> crossing = hitBy( at( 20, 20.4 ), at( 20, 20.8 ) );

    BOOST_CHECK( std::ranges::find( crossing, between ) != crossing.end() );
    BOOST_CHECK( std::ranges::find( crossing, farArc ) == crossing.end() );
}


BOOST_AUTO_TEST_SUITE_END()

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
 * @file test_pns_center_break.cpp
 *
 * A press on the center handle of a selected straight track breaks it, as Altium's "Break a track segment" does
 * (#1086): the segment's ends stay, and a middle piece follows the cursor on two new 45-degree joints, neither hugging
 * nor pushing. Held here at the router: the start-point choice of a drag, the break in one drag session and one
 * commit, a cancel and a drag back to the line that change nothing, the slide from elsewhere on the track, the middle
 * piece that never vanishes, a release over a collision that is not put down, and the tracks refused a handle.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <set>
#include <vector>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>

#include <router/center_break_handle.h>
#include <router/pns_dragger.h>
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


/// The router's interface, counting what a drag puts down: the items it removes and adds, and its commits
class COUNTING_IFACE : public PNS_KICAD_IFACE_BASE
{
public:
    void AddItem( PNS::ITEM* aItem ) override
    {
        m_added++;
        PNS_KICAD_IFACE_BASE::AddItem( aItem );
    }

    void RemoveItem( PNS::ITEM* aItem ) override
    {
        m_removed++;
        PNS_KICAD_IFACE_BASE::RemoveItem( aItem );
    }

    void Commit() override { m_commits++; }

    int m_added = 0;
    int m_removed = 0;
    int m_commits = 0;
};


/**
 * A router on a board with a 30 mm track of net SIG between two pads, a track of net OTHER 6 mm below its middle,
 * and a 2 mm track of net SHORT for the shortest segment that can be broken.
 */
struct CENTER_BREAK_FIXTURE
{
    CENTER_BREAK_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board = std::make_unique<BOARD>();
        m_board->SetCopperLayerCount( 2 );

        m_net = addNet( wxT( "SIG" ), 1 );
        NETINFO_ITEM* other = addNet( wxT( "OTHER" ), 2 );
        NETINFO_ITEM* shortNet = addNet( wxT( "SHORT" ), 3 );

        addPad( wxT( "J1" ), VECTOR2I( mm( 5 ), mm( 10 ) ), m_net );
        addPad( wxT( "J2" ), VECTOR2I( mm( 35 ), mm( 10 ) ), m_net );
        m_track = addTrack( VECTOR2I( mm( 5 ), mm( 10 ) ), VECTOR2I( mm( 35 ), mm( 10 ) ), m_net );

        addTrack( VECTOR2I( mm( 15 ), mm( 16 ) ), VECTOR2I( mm( 25 ), mm( 16 ) ), other );

        m_shortTrack = addTrack( VECTOR2I( mm( 50 ), mm( 30 ) ), VECTOR2I( mm( 52 ), mm( 30 ) ), shortNet );

        m_iface.SetBoard( m_board.get() );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
    }

    NETINFO_ITEM* addNet( const wxString& aName, int aCode )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( m_board.get(), aName, aCode );
        m_board->Add( net );
        return net;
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

    /// Starts a drag of a track from a point, as the router tool does, in highlight mode unless told otherwise
    void startDrag( PCB_TRACK* aTrack, const VECTOR2I& aGrab, int aDragMode,
                    PNS::PNS_MODE aMode = PNS::RM_MarkObstacles, bool aAreViolationsAllowed = false )
    {
        m_settings.SetMode( aMode );
        m_settings.SetAllowDRCViolations( aAreViolationsAllowed );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( aTrack );
        BOOST_REQUIRE( segment );
        m_draggedNet = segment->Net();

        PNS::ITEM_SET items;
        items.Add( segment );
        BOOST_REQUIRE( m_router.StartDragging( aGrab, items, aDragMode ) );
    }

    /// The router's dragger, as the drag is going
    const PNS::DRAGGER* dragger() { return dynamic_cast<const PNS::DRAGGER*>( m_router.GetDragger() ); }

    /// The segments of the dragged net in the router's world, the commit's result once put down
    std::vector<SEG> netSegments()
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( m_draggedNet, items, PNS::ITEM::SEGMENT_T );
        std::vector<SEG> segments;

        for( const PNS::ITEM* item : items )
            segments.push_back( static_cast<const PNS::SEGMENT*>( item )->Seg() );

        return segments;
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
    NETINFO_ITEM*          m_net = nullptr;
    PCB_TRACK*             m_track = nullptr;
    PCB_TRACK*             m_shortTrack = nullptr;
    PNS::NET_HANDLE        m_draggedNet = nullptr;
    COUNTING_IFACE         m_iface;
    PNS::ROUTING_SETTINGS  m_settings;
    PNS::ROUTER            m_router;
};


/// The SIG track's middle, where its center handle is
const VECTOR2I CENTER( 20000000, 10000000 );
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsCenterBreak, CENTER_BREAK_FIXTURE )


BOOST_AUTO_TEST_CASE( AGrabNearAnEndDragsTheCornerElsewhereSlidesAndTheCenterHandleBreaks )
{
    // Within half the track's width of its end: the corner
    startDrag( m_track, VECTOR2I( mm( 5.1 ), mm( 10 ) ), PNS::DM_ANY );
    BOOST_CHECK( dragger()->Mode() == PNS::DM_CORNER );
    BOOST_CHECK( !dragger()->IsBreak() );
    m_router.StopRouting();

    // Anywhere else, the middle included: the slide
    startDrag( m_track, CENTER, PNS::DM_ANY );
    BOOST_CHECK( dragger()->Mode() == PNS::DM_SEGMENT );
    BOOST_CHECK( !dragger()->IsBreak() );
    m_router.StopRouting();

    // Asked to break, at the center handle: the break, which neither hugs nor pushes
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK, PNS::RM_Shove );
    BOOST_CHECK( dragger()->Mode() == PNS::DM_SEGMENT );
    BOOST_CHECK( dragger()->IsBreak() );
    bool dragStatus = false;
    BOOST_CHECK( dragger()->GetForceMarkObstaclesMode( &dragStatus ) );
    m_router.StopRouting();
}


BOOST_AUTO_TEST_CASE( TheBreakKeepsTheEndsAndPutsDownAMiddlePieceOnTwoJointsInOneCommit )
{
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK );
    m_router.Move( VECTOR2I( mm( 20 ), mm( 13 ) ), nullptr );
    BOOST_REQUIRE( m_router.FixRoute( VECTOR2I( mm( 20 ), mm( 13 ) ), nullptr, false, false ) );
    m_router.StopRouting();

    // One commit: one undo step in the editor
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );

    // The two outer pieces a quarter of the length long from the ends, two 45-degree joints, and the middle piece
    // 3 mm off the line, as long as the half of the segment less what the joints took
    const double     quarter = mm( 30 ) * PNS::DRAGGER::BREAK_POINT_FRACTION;
    std::vector<SEG> segments = netSegments();
    BOOST_REQUIRE_EQUAL( segments.size(), 5 );

    int  joints = 0;
    bool hasStart = false, hasEnd = false, hasMiddle = false;

    for( const SEG& seg : segments )
    {
        const VECTOR2I d = seg.B - seg.A;

        if( d.y == 0 && seg.A.y == mm( 10 ) && std::min( seg.A.x, seg.B.x ) == mm( 5 ) )
            hasStart = std::abs( d.x ) == KiROUND( quarter );
        else if( d.y == 0 && seg.A.y == mm( 10 ) && std::max( seg.A.x, seg.B.x ) == mm( 35 ) )
            hasEnd = std::abs( d.x ) == KiROUND( quarter );
        else if( d.y == 0 && seg.A.y == mm( 13 ) )
            hasMiddle = std::abs( d.x ) == mm( 30 ) - 2 * KiROUND( quarter ) - 2 * mm( 3 );
        else if( std::abs( d.x ) == std::abs( d.y ) )
            joints++;
    }

    BOOST_CHECK( hasStart );
    BOOST_CHECK( hasEnd );
    BOOST_CHECK( hasMiddle );
    BOOST_CHECK_EQUAL( joints, 2 );
}


BOOST_AUTO_TEST_CASE( ACanceledBreakLeavesTheSegmentWhole )
{
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK );
    m_router.Move( VECTOR2I( mm( 20 ), mm( 13 ) ), nullptr );
    m_router.StopRouting();

    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
    BOOST_CHECK_EQUAL( m_iface.m_added + m_iface.m_removed, 0 );
    BOOST_CHECK_EQUAL( netSegments().size(), 1 );
}


BOOST_AUTO_TEST_CASE( ABreakDraggedBackToItsLineLeavesOneSegmentAndChangesNothing )
{
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK );
    m_router.Move( VECTOR2I( mm( 20 ), mm( 13 ) ), nullptr );
    m_router.Move( CENTER, nullptr );
    m_router.FixRoute( CENTER, nullptr, false, false );
    m_router.StopRouting();

    // Nothing removed or added: no undo entry
    BOOST_CHECK_EQUAL( m_iface.m_added + m_iface.m_removed, 0 );

    std::vector<SEG> segments = netSegments();
    BOOST_REQUIRE_EQUAL( segments.size(), 1 );
    BOOST_CHECK( segments[0] == SEG( VECTOR2I( mm( 5 ), mm( 10 ) ), VECTOR2I( mm( 35 ), mm( 10 ) ) )
                 || segments[0] == SEG( VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 5 ), mm( 10 ) ) ) );
}


BOOST_AUTO_TEST_CASE( TheShortestSegmentKeepsAMiddlePieceHoweverFarItIsDragged )
{
    const VECTOR2I center( mm( 51 ), mm( 30 ) );
    startDrag( m_shortTrack, center, PNS::DM_SEGMENT | PNS::DM_BREAK, PNS::RM_MarkObstacles, true );
    BOOST_REQUIRE( dragger()->IsBreak() );

    for( const VECTOR2I& point :
         { VECTOR2I( mm( 51 ), mm( 80 ) ), VECTOR2I( mm( 51 ), mm( 30.01 ) ), VECTOR2I( mm( 90 ), mm( -20 ) ) } )
    {
        m_router.Move( point, nullptr );

        PNS::ITEM_SET traces = m_router.GetDragger()->Traces();

        BOOST_REQUIRE_EQUAL( traces.Size(), 1 );
        const PNS::LINE* line = dynamic_cast<const PNS::LINE*>( traces[0] );
        BOOST_REQUIRE( line );
        const SHAPE_LINE_CHAIN& chain = line->CLine();

        // The ends where they were, and the middle piece off the line, parallel to it, pointing the way it does, and
        // at least a track width long: never folded back over itself
        const VECTOR2I first = chain.CPoint( 0 );
        const VECTOR2I last = chain.CLastPoint();
        BOOST_CHECK( ( first == VECTOR2I( mm( 50 ), mm( 30 ) ) && last == VECTOR2I( mm( 52 ), mm( 30 ) ) )
                     || ( first == VECTOR2I( mm( 52 ), mm( 30 ) ) && last == VECTOR2I( mm( 50 ), mm( 30 ) ) ) );

        int middles = 0;

        for( int i = 0; i < chain.SegmentCount(); i++ )
        {
            const SEG seg = chain.CSegment( i );

            if( seg.A.y != seg.B.y || seg.A.y == mm( 30 ) )
                continue;

            middles++;
            BOOST_CHECK_GT( ( seg.B.x - seg.A.x ) * ( last.x - first.x ), 0 );
            BOOST_CHECK_GE( seg.Length(), m_shortTrack->GetWidth() );
        }

        BOOST_CHECK_EQUAL( middles, 1 );
    }

    m_router.StopRouting();
}


BOOST_AUTO_TEST_CASE( AReleaseOverACollisionIsNotPutDownUnlessViolationsAreAllowed )
{
    // Over the other net's track the collision shows as the drag is released
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK );
    m_router.Move( VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr );

    bool isLegal = true;
    BOOST_CHECK( dragger()->GetForceMarkObstaclesMode( &isLegal ) );
    BOOST_CHECK( !isLegal );

    BOOST_CHECK( !m_router.FixRoute( VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr, false, false ) );
    m_router.StopRouting();
    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
    BOOST_CHECK_EQUAL( netSegments().size(), 1 );

    // Allowed, it is put down where it was released
    startDrag( m_track, CENTER, PNS::DM_SEGMENT | PNS::DM_BREAK, PNS::RM_MarkObstacles, true );
    m_router.Move( VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr );
    BOOST_CHECK( m_router.FixRoute( VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr, false, false ) );
    m_router.StopRouting();
    BOOST_CHECK_EQUAL( netSegments().size(), 5 );
}


BOOST_AUTO_TEST_CASE( TheHandleIsOfferedOnlyOnAStraightUnlockedTrackOfNoPairLongEnoughOnScreen )
{
    // 30 mm at 0.1 mm a pixel is 300 px: offered, and pressed only within 6 px of the center
    const double worldPerPixel = mm( 0.1 );
    BOOST_CHECK( CENTER_BREAK::IsOffered( *m_track, worldPerPixel ) );
    BOOST_CHECK( CENTER_BREAK::IsPressed( *m_track, CENTER, worldPerPixel ) );
    BOOST_CHECK( CENTER_BREAK::IsPressed( *m_track, CENTER + VECTOR2I( mm( 0.5 ), 0 ), worldPerPixel ) );
    BOOST_CHECK( !CENTER_BREAK::IsPressed( *m_track, CENTER + VECTOR2I( mm( 0.7 ), 0 ), worldPerPixel ) );
    BOOST_CHECK( !CENTER_BREAK::IsPressed( *m_track, VECTOR2I( mm( 10 ), mm( 10 ) ), worldPerPixel ) );

    // Shorter on screen than 48 px: no handle (2 mm at 0.05 mm a pixel is 40 px, at 0.04 mm 50 px)
    BOOST_CHECK( !CENTER_BREAK::IsOffered( *m_shortTrack, mm( 0.05 ) ) );
    BOOST_CHECK( CENTER_BREAK::IsOffered( *m_shortTrack, mm( 0.04 ) ) );

    // Locked: none
    m_track->SetLocked( true );
    BOOST_CHECK( !CENTER_BREAK::IsOffered( *m_track, worldPerPixel ) );
    m_track->SetLocked( false );

    // An arc: none
    PCB_ARC* arc = new PCB_ARC( m_board.get() );
    arc->SetStart( VECTOR2I( mm( 5 ), mm( 40 ) ) );
    arc->SetMid( VECTOR2I( mm( 20 ), mm( 34 ) ) );
    arc->SetEnd( VECTOR2I( mm( 35 ), mm( 40 ) ) );
    arc->SetWidth( mm( 0.25 ) );
    arc->SetLayer( F_Cu );
    arc->SetNet( m_net );
    m_board->Add( arc );
    BOOST_CHECK( !CENTER_BREAK::IsOffered( *arc, worldPerPixel ) );

    // A track of a differential pair: none
    NETINFO_ITEM* positive = addNet( wxT( "USB_P" ), 10 );
    addNet( wxT( "USB_N" ), 11 );
    PCB_TRACK* pairTrack = addTrack( VECTOR2I( mm( 5 ), mm( 60 ) ), VECTOR2I( mm( 35 ), mm( 60 ) ), positive );
    BOOST_CHECK( !CENTER_BREAK::IsOffered( *pairTrack, worldPerPixel ) );
}


// A press breaks only where the handle was showing when the button went down: on the handle of a track selected before
// the press and not locked. A drag that overrides a lock unlocks the track before the press is judged, so the track is
// unlocked here as it is then, and the lock is passed as it was.
BOOST_AUTO_TEST_CASE( APressBreaksOnlyWhereTheHandleWasShowing )
{
    const double worldPerPixel = mm( 0.1 );

    BOOST_CHECK( CENTER_BREAK::BreaksOnPress( *m_track, CENTER, worldPerPixel, false ) );

    // No press on a track selected before it: a key, a menu, or a press that itself selected the track
    BOOST_CHECK( !CENTER_BREAK::BreaksOnPress( *m_track, std::nullopt, worldPerPixel, false ) );

    // The track was locked, its lock overridden for the drag
    BOOST_CHECK( !CENTER_BREAK::BreaksOnPress( *m_track, CENTER, worldPerPixel, true ) );

    // Selected and unlocked, pressed away from the handle: it slides
    BOOST_CHECK( !CENTER_BREAK::BreaksOnPress( *m_track, CENTER + VECTOR2I( mm( 0.7 ), 0 ), worldPerPixel, false ) );
}

BOOST_AUTO_TEST_SUITE_END()

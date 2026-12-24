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

#include <map>
#include <memory>
#include <tuple>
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
#include <router/pns_conflict_mode.h>
#include <router/pns_drag_algo.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_multi_dragger.h>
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
 * A router on a board ready to drag, with three places to drag in:
 *
 * - a track of net SIG straight between two pads, a track of net OTHER below it, and a pad of OTHER further down;
 * - two parallel tracks of nets BUS0 and BUS1 between pads, dragged together, with a track and a pad of OTHER below
 *   them as before;
 * - a track of net CROSSED between pads that a track of OTHER crosses.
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

        for( int bus = 0; bus < 2; bus++ )
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( m_board.get(), wxString::Format( wxT( "BUS%d" ), bus ), 3 + bus );
            m_board->Add( net );

            const int y = mm( 40 + 4 * bus );
            addPad( wxString::Format( wxT( "B%d" ), 2 * bus ), VECTOR2I( mm( 5 ), y ), net );
            addPad( wxString::Format( wxT( "B%d" ), 2 * bus + 1 ), VECTOR2I( mm( 35 ), y ), net );
            m_busTracks.push_back( addTrack( VECTOR2I( mm( 5 ), y ), VECTOR2I( mm( 35 ), y ), net ) );
        }

        addTrack( VECTOR2I( mm( 15 ), mm( 50 ) ), VECTOR2I( mm( 25 ), mm( 50 ) ), other );
        addPad( wxT( "J4" ), VECTOR2I( mm( 20 ), mm( 56 ) ), other );

        m_crossedNet = new NETINFO_ITEM( m_board.get(), wxT( "CROSSED" ), 5 );
        m_board->Add( m_crossedNet );
        addPad( wxT( "C1" ), VECTOR2I( mm( 50 ), mm( 10 ) ), m_crossedNet );
        addPad( wxT( "C2" ), VECTOR2I( mm( 80 ), mm( 10 ) ), m_crossedNet );
        m_crossedTrack = addTrack( VECTOR2I( mm( 50 ), mm( 10 ) ), VECTOR2I( mm( 80 ), mm( 10 ) ), m_crossedNet );
        addTrack( VECTOR2I( mm( 65 ), mm( 4 ) ), VECTOR2I( mm( 65 ), mm( 16 ) ), other );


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
        startDragOf( { m_track }, VECTOR2I( mm( 20 ), mm( 10 ) ), aMode, aDragMode );
    }

    /// Start dragging the tracks from the point, on the board as it is (an earlier drag's commit is forgotten)
    void startDragOf( const std::vector<PCB_TRACK*>& aTracks, const VECTOR2I& aGrab, PNS::PNS_MODE aMode, int aDragMode,
                      bool aAreViolationsAllowed = false )
    {
        m_settings.SetMode( aMode );
        m_settings.SetAllowDRCViolations( aAreViolationsAllowed );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM_SET items;

        for( PCB_TRACK* track : aTracks )
        {
            PNS::ITEM* segment = m_router.GetWorld()->FindItemByParent( track );
            BOOST_REQUIRE( segment );
            items.Add( segment );
        }

        m_draggedNet = aTracks.front()->GetNet();
        BOOST_REQUIRE( m_router.StartDragging( aGrab, items, aDragMode ) );
    }

    /// The board's length of the dragged net before the drag, as the router tool measures it once per drag
    long long boardLength() const
    {
        std::optional<HEADS_UP_HIGHLIGHT> highlight = HeadsUpHighlight( *m_board, m_draggedNet->GetNetCode() );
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

    SETTINGS_MANAGER        m_settingsManager;
    std::unique_ptr<BOARD>  m_board;
    NETINFO_ITEM*           m_net = nullptr;
    PCB_TRACK*              m_track = nullptr;
    std::vector<PCB_TRACK*> m_busTracks;
    NETINFO_ITEM*           m_crossedNet = nullptr;
    PCB_TRACK*              m_crossedTrack = nullptr;
    NETINFO_ITEM*           m_draggedNet = nullptr;
    PNS_KICAD_IFACE_BASE    m_iface;
    PNS::ROUTING_SETTINGS   m_settings;
    PNS::ROUTER             m_router;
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
    // The world and the board as they are when the drag starts, before anything is put down
    startDrag( PNS::RM_Shove, PNS::DM_ANY );

    const PNS::NET_HANDLE net = m_router.GetWorld()->FindItemByParent( m_track )->Net();
    const long long       worldBefore = netCopperLength( m_router.GetWorld(), net );
    const long long       before = boardLength();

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


BOOST_AUTO_TEST_CASE( SeveralTracksAreTracksDraggedAt45Degrees )
{
    // Asked free-angle, the dragger of several segments drags them at 45 degrees all the same
    startDragOf( m_busTracks, VECTOR2I( mm( 20 ), mm( 40 ) ), PNS::RM_Shove, PNS::DM_ANY | PNS::DM_FREE_ANGLE );

    const HEADS_UP_DRAG drag = moveTo( VECTOR2I( mm( 20 ), mm( 43 ) ), true );
    BOOST_CHECK( drag.item == HEADS_UP_DRAG_ITEM::SEVERAL );
    BOOST_CHECK( !drag.isFreeAngle );
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0], wxS( "Drag Tracks 45-degree:Shove, Legal" ) );
}


/**
 * What the line says a click does is what a click does, for each dragger the router drags tracks with: one track, two
 * together, and one that another net's track crosses; in each router mode, with and without violations
 * allowed, 45 degree and free angle, at places on and off what is in the way. The click is the router tool's (a plain
 * click, and a Ctrl+click where the plain one put nothing down).
 */
BOOST_AUTO_TEST_CASE( AClickDoesWhatTheLineSaysItDoes )
{
    struct PLACE
    {
        const char*             name;
        std::vector<PCB_TRACK*> tracks;
        VECTOR2I                grab;
        std::vector<int>        pullsTo; ///< millimeters down the board, from the grab straight down
    };

    const std::vector<PLACE> places = {
        { "one track", { m_track }, VECTOR2I( mm( 20 ), mm( 10 ) ), { 13, 16, 18, 21, 22, 23, 26 } },
        { "two tracks", m_busTracks, VECTOR2I( mm( 20 ), mm( 40 ) ), { 43, 46, 48, 50, 52, 55, 56, 57, 60 } },
        { "a crossed track", { m_crossedTrack }, VECTOR2I( mm( 60 ), mm( 10 ) ), { 11, 12, 13, 16 } }
    };

    const struct
    {
        PNS::PNS_MODE mode;
        bool          areViolationsAllowed;
    } modes[] = { { PNS::RM_Shove, false },
                  { PNS::RM_Walkaround, false },
                  { PNS::RM_MarkObstacles, false },
                  { PNS::RM_MarkObstacles, true } };

    std::set<HEADS_UP_DRAG_RESULT> seen;

    for( const PLACE& place : places )
    {
        for( const auto& mode : modes )
        {
            for( bool isFreeAngle : { false, true } )
            {
                for( int pull : place.pullsTo )
                {
                    const VECTOR2I point( place.grab.x, mm( pull ) );

                    startDragOf( place.tracks, place.grab, mode.mode,
                                 PNS::DM_ANY | ( isFreeAngle ? PNS::DM_FREE_ANGLE : 0 ), mode.areViolationsAllowed );

                    const HEADS_UP_DRAG drag = moveTo( point, isFreeAngle );
                    const wxString      said = BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0];

                    // Whether the copper the drag shows collides, read before the click
                    bool          isColliding = false;
                    PNS::ITEM_SET shown = m_router.GetDragger()->Traces();

                    for( PNS::ITEM* item : shown.Items() )
                        isColliding |= m_router.GetDragger()->CurrentNode()->CheckColliding( item ).has_value();

                    const bool isPutDown = m_router.FixRoute( point, nullptr, false, false );
                    const bool isPutDownByCtrl = !isPutDown && m_router.FixRoute( point, nullptr, false, true );

                    if( m_router.RoutingInProgress() )
                        m_router.StopRouting();

                    seen.insert( drag.result );

                    BOOST_TEST_CONTEXT( place.name << ", mode " << static_cast<int>( mode.mode )
                                                   << ( mode.areViolationsAllowed ? " allowing violations" : "" )
                                                   << ( isFreeAngle ? ", free angle" : "" ) << ", pulled to " << pull
                                                   << " mm: \"" << said << "\"" )
                    {
                        // What it says of the rules: legal and held copper collides with nothing, a violation does
                        const bool isSaidToViolate = drag.result == HEADS_UP_DRAG_RESULT::VIOLATION
                                                     || drag.result == HEADS_UP_DRAG_RESULT::VIOLATION_FORCIBLE
                                                     || drag.result == HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN;

                        if( drag.result != HEADS_UP_DRAG_RESULT::BLOCKED )
                            BOOST_CHECK_EQUAL( isColliding, isSaidToViolate );

                        // and what it says of a click
                        switch( drag.result )
                        {
                        case HEADS_UP_DRAG_RESULT::LEGAL:
                        case HEADS_UP_DRAG_RESULT::HELD:
                        case HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN: BOOST_CHECK( isPutDown ); break;

                        case HEADS_UP_DRAG_RESULT::VIOLATION_FORCIBLE:
                            BOOST_CHECK( !isPutDown );
                            BOOST_CHECK( isPutDownByCtrl );
                            break;

                        case HEADS_UP_DRAG_RESULT::BLOCKED:
                        case HEADS_UP_DRAG_RESULT::VIOLATION:
                            BOOST_CHECK( !isPutDown );
                            BOOST_CHECK( !isPutDownByCtrl );
                            break;
                        }
                    }
                }
            }
        }
    }

    // The places reach these. A drag forced to highlight collisions (only Ctrl+click puts it down) and several segments
    // that can neither shove nor walk around (nothing is put down) are not reached on this board: those two are the
    // model's test alone (HeadsUpModel)
    for( HEADS_UP_DRAG_RESULT result : { HEADS_UP_DRAG_RESULT::LEGAL, HEADS_UP_DRAG_RESULT::HELD,
                                         HEADS_UP_DRAG_RESULT::VIOLATION, HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN } )
    {
        BOOST_CHECK_MESSAGE( seen.count( result ), "no place gave result " << static_cast<int>( result ) );
    }
}


/**
 * Two tracks dragged together onto another net's track in Highlight collisions mode are not put down, as one track is
 * not, and the line says so (#1071: they were put down, and the line said a click would).
 */
BOOST_AUTO_TEST_CASE( TwoTracksHighlightingACollisionAreNotPutDown )
{
    startDragOf( m_busTracks, VECTOR2I( mm( 20 ), mm( 40 ) ), PNS::RM_MarkObstacles, PNS::DM_ANY );

    const PNS::NET_HANDLE net = m_router.GetWorld()->FindItemByParent( m_busTracks[1] )->Net();
    const long long       worldBefore = netCopperLength( m_router.GetWorld(), net );

    // The lower of the two onto the other net's track
    const VECTOR2I      point( mm( 20 ), mm( 46 ) );
    const HEADS_UP_DRAG drag = moveTo( point );
    BOOST_CHECK( drag.item == HEADS_UP_DRAG_ITEM::SEVERAL );
    BOOST_CHECK( drag.result == HEADS_UP_DRAG_RESULT::VIOLATION );

    BOOST_CHECK( !m_router.FixRoute( point, nullptr, false, false ) );
    BOOST_CHECK( !m_router.FixRoute( point, nullptr, false, true ) );
    BOOST_CHECK_EQUAL( netCopperLength( m_router.GetWorld(), net ), worldBefore );

    // and allowed, they are put down where they collide
    startDragOf( m_busTracks, VECTOR2I( mm( 20 ), mm( 40 ) ), PNS::RM_MarkObstacles, PNS::DM_ANY, true );
    BOOST_CHECK( moveTo( point ).result == HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN );
    BOOST_CHECK( m_router.FixRoute( point, nullptr, false, false ) );
}


/**
 * Shift+R during a drag stores another mode, which a drag of one track keeps out of until the next drag (#517), while
 * a drag of several reads it at its next step: the line says the mode each drag is in, not the one stored (#515).
 */
BOOST_AUTO_TEST_CASE( TheLineSaysTheModeTheDragIsIn )
{
    startDrag( PNS::RM_Shove, PNS::DM_ANY );
    m_settings.SetMode( PNS::RM_Walkaround );
    BOOST_CHECK( moveTo( VECTOR2I( mm( 20 ), mm( 13 ) ) ).routerMode == HEADS_UP_ROUTER_MODE::SHOVE );
    m_router.StopRouting();

    startDragOf( m_busTracks, VECTOR2I( mm( 20 ), mm( 40 ) ), PNS::RM_Shove, PNS::DM_ANY );
    m_settings.SetMode( PNS::RM_Walkaround );
    BOOST_CHECK( moveTo( VECTOR2I( mm( 20 ), mm( 43 ) ) ).routerMode == HEADS_UP_ROUTER_MODE::WALK_AROUND );
    m_router.StopRouting();

    // Highlighting with violations allowed is Ignore obstacles
    startDrag( PNS::RM_MarkObstacles, PNS::DM_ANY );
    m_settings.SetAllowDRCViolations( true );
    BOOST_CHECK( moveTo( VECTOR2I( mm( 20 ), mm( 13 ) ) ).routerMode == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES );
}


BOOST_AUTO_TEST_SUITE_END()


namespace
{
/// A segment of copper, by its two ends' coordinates in order, so that sets of them compare by place
using COPPER = std::tuple<int, int, int, int, int>;


/// The copper a drag in hand has put down: the dragger's changes to the board, each segment by its ends and layer
std::set<COPPER> draggedCopper( PNS::ROUTER& aRouter )
{
    std::set<COPPER> copper;

    if( !aRouter.GetDragger() || !aRouter.GetDragger()->CurrentNode() )
        return copper;

    PNS::NODE::ITEM_VECTOR removed;
    PNS::NODE::ITEM_VECTOR added;
    aRouter.GetDragger()->CurrentNode()->GetUpdatedItems( removed, added );

    for( const PNS::ITEM* item : added )
    {
        if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
        {
            VECTOR2I a = segment->Seg().A;
            VECTOR2I b = segment->Seg().B;

            if( std::tie( b.x, b.y ) < std::tie( a.x, a.y ) )
                std::swap( a, b );

            copper.insert( { a.x, a.y, b.x, b.y, segment->Layer() } );
        }
    }

    return copper;
}


const char* modeName( PNS::CONFLICT_MODE aMode )
{
    switch( aMode )
    {
    case PNS::CONFLICT_MODE::IGNORE_OBSTACLES: return "ignore";
    case PNS::CONFLICT_MODE::WALK_AROUND: return "walk around";
    case PNS::CONFLICT_MODE::SHOVE: return "shove";
    case PNS::CONFLICT_MODE::STOP: return "stop";
    }

    return "?";
}
} // namespace


namespace
{
struct MODE_CYCLE_FIXTURE : public HEADS_UP_DRAG_FIXTURE
{
    /// Start a drag of the board items from the grab point in the mode, and take it to the cursor
    void startIn( PNS::CONFLICT_MODE aMode, const std::vector<BOARD_ITEM*>& aItems, const VECTOR2I& aGrab,
                  int aDragMode, const VECTOR2I& aCursor )
    {
        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM_SET items;

        for( BOARD_ITEM* item : aItems )
        {
            PNS::ITEM* routerItem = m_router.GetWorld()->FindItemByParent( item );
            BOOST_REQUIRE( routerItem );
            items.Add( routerItem );
        }

        BOOST_REQUIRE( m_router.StartDragging( aGrab, items, aDragMode ) );
        m_router.Move( aCursor, nullptr );
    }

    /**
     * Round the whole cycle from each mode: each press must put down what a drag started in that mode puts down, with
     * the dragger in the mode set. The modes named in @a aDiffering must put down different copper here, so that the
     * comparisons can tell them apart.
     */
    void checkEachPress( const std::vector<BOARD_ITEM*>& aItems, const VECTOR2I& aGrab, int aDragMode,
                         const VECTOR2I& aCursor, const std::vector<PNS::CONFLICT_MODE>& aDiffering )
    {
        std::map<PNS::CONFLICT_MODE, std::set<COPPER>> startedIn;

        for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
        {
            startIn( mode, aItems, aGrab, aDragMode, aCursor );
            startedIn[mode] = draggedCopper( m_router );
        }

        for( size_t ii = 0; ii < aDiffering.size(); ii++ )
        {
            for( size_t jj = ii + 1; jj < aDiffering.size(); jj++ )
            {
                BOOST_TEST_INFO( modeName( aDiffering[ii] ) << " against " << modeName( aDiffering[jj] ) );
                BOOST_REQUIRE( startedIn[aDiffering[ii]] != startedIn[aDiffering[jj]] );
            }
        }

        for( PNS::CONFLICT_MODE from : PNS::CONFLICT_MODE_CYCLE )
        {
            startIn( from, aItems, aGrab, aDragMode, aCursor );

            for( size_t press = 0; press < PNS::CONFLICT_MODE_CYCLE.size(); press++ )
            {
                const PNS::CONFLICT_MODE now = PNS::CycleConflictMode( m_router, aCursor, nullptr );

                BOOST_TEST_INFO( "from " << modeName( from ) << " to " << modeName( now ) );
                BOOST_REQUIRE( m_router.RoutingInProgress() );
                BOOST_CHECK( m_router.GetDragger()->CurrentMode() == m_settings.Mode() );
                BOOST_CHECK( draggedCopper( m_router ) == startedIn[now] );
            }
        }
    }
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsModeCycleWhileDragging, MODE_CYCLE_FIXTURE )


/**
 * R2 (#517): Shift+R while sliding a track starts the drag again from where it was started, in the next mode, and takes
 * it back to the cursor: what it puts down is what a drag started in that mode puts down at the same point.
 */
BOOST_AUTO_TEST_CASE( ADragSwitchedToAModeEqualsADragStartedInIt )
{
    // Onto the OTHER track at 16 mm
    checkEachPress(
            { m_track }, VECTOR2I( mm( 20 ), mm( 10 ) ), PNS::DM_ANY, VECTOR2I( mm( 20 ), mm( 16 ) ),
            { PNS::CONFLICT_MODE::IGNORE_OBSTACLES, PNS::CONFLICT_MODE::WALK_AROUND, PNS::CONFLICT_MODE::SHOVE } );
}


/// A via dragged onto another net's track
BOOST_AUTO_TEST_CASE( AViaDragSwitchedToAModeEqualsAViaDragStartedInIt )
{
    NETINFO_ITEM* net = new NETINFO_ITEM( m_board.get(), wxT( "THROUGH" ), 7 );
    m_board->Add( net );

    addTrack( VECTOR2I( mm( 100 ), mm( 70 ) ), VECTOR2I( mm( 120 ), mm( 70 ) ), net );

    PCB_TRACK* back = addTrack( VECTOR2I( mm( 120 ), mm( 70 ) ), VECTOR2I( mm( 140 ), mm( 70 ) ), net );
    back->SetLayer( B_Cu );

    PCB_VIA* via = new PCB_VIA( m_board.get() );
    via->SetPosition( VECTOR2I( mm( 120 ), mm( 70 ) ) );
    via->SetLayerPair( F_Cu, B_Cu );
    via->SetWidth( PADSTACK::ALL_LAYERS, mm( 0.6 ) );
    via->SetDrill( mm( 0.3 ) );
    via->SetNet( net );
    m_board->Add( via );

    addTrack( VECTOR2I( mm( 125 ), mm( 60 ) ), VECTOR2I( mm( 125 ), mm( 80 ) ), m_board->FindNet( wxT( "OTHER" ) ) );

    checkEachPress( { via }, via->GetPosition(), PNS::DM_VIA, VECTOR2I( mm( 125 ), mm( 72 ) ),
                    { PNS::CONFLICT_MODE::IGNORE_OBSTACLES, PNS::CONFLICT_MODE::SHOVE } );
}


/// Both tracks of a coupled pair, which the router drags together (MULTI_DRAGGER), onto another net's track
BOOST_AUTO_TEST_CASE( ACoupledPairsDragSwitchedToAModeEqualsOneStartedInIt )
{
    std::vector<BOARD_ITEM*> tracks;

    for( int side = 0; side < 2; side++ )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( m_board.get(), side ? wxT( "CPL_N" ) : wxT( "CPL_P" ), 8 + side );
        m_board->Add( net );

        PCB_TRACK* track = addTrack( VECTOR2I( mm( 100 ), mm( 90 + 0.5 * side ) ),
                                     VECTOR2I( mm( 140 ), mm( 90 + 0.5 * side ) ), net );
        track->SetWidth( mm( 0.2 ) );
        tracks.push_back( track );
    }

    addTrack( VECTOR2I( mm( 110 ), mm( 95 ) ), VECTOR2I( mm( 130 ), mm( 95 ) ), m_board->FindNet( wxT( "OTHER" ) ) );
    m_settings.SetKeepDPCouplingWhenDragging( true );

    startIn( PNS::CONFLICT_MODE::SHOVE, { tracks.front() }, VECTOR2I( mm( 120 ), mm( 90 ) ), PNS::DM_ANY,
             VECTOR2I( mm( 120 ), mm( 95 ) ) );
    BOOST_REQUIRE( dynamic_cast<PNS::MULTI_DRAGGER*>( m_router.GetDragger() ) );

    checkEachPress( { tracks.front() }, VECTOR2I( mm( 120 ), mm( 90 ) ), PNS::DM_ANY, VECTOR2I( mm( 120 ), mm( 95 ) ),
                    { PNS::CONFLICT_MODE::IGNORE_OBSTACLES, PNS::CONFLICT_MODE::SHOVE } );
}


/// A corner drag is started again from the corner it held: the point it was started from says which end moves
BOOST_AUTO_TEST_CASE( ACornerDragStartsAgainFromTheCornerItHeld )
{
    NETINFO_ITEM* bent = new NETINFO_ITEM( m_board.get(), wxT( "BENT" ), 6 );
    m_board->Add( bent );

    PCB_TRACK* first = addTrack( VECTOR2I( mm( 100 ), mm( 30 ) ), VECTOR2I( mm( 110 ), mm( 30 ) ), bent );
    addTrack( VECTOR2I( mm( 110 ), mm( 30 ) ), VECTOR2I( mm( 110 ), mm( 40 ) ), bent );

    const VECTOR2I corner( mm( 110 ), mm( 30 ) );
    const VECTOR2I cursor( mm( 113 ), mm( 27 ) );


    startIn( PNS::CONFLICT_MODE::WALK_AROUND, { first }, corner, PNS::DM_CORNER, cursor );
    const std::set<COPPER> startedInWalkAround = draggedCopper( m_router );

    // The corner went to the cursor, and the far ends stayed
    BOOST_REQUIRE( !startedInWalkAround.empty() );

    startIn( PNS::CONFLICT_MODE::SHOVE, { first }, corner, PNS::DM_CORNER, cursor );

    for( int press = 0; press < 3; press++ )
        PNS::CycleConflictMode( m_router, cursor, nullptr );

    BOOST_REQUIRE( PNS::ConflictModeOf( m_settings ) == PNS::CONFLICT_MODE::WALK_AROUND );
    BOOST_CHECK( draggedCopper( m_router ) == startedInWalkAround );
}


/// The drag started again keeps hold of the same track at the same place: the drag line says the new mode (R3)
BOOST_AUTO_TEST_CASE( TheDragLineSaysTheModeAfterAPress )
{
    startDrag( PNS::PNS_MODE::RM_Shove, PNS::DM_ANY );
    moveTo( VECTOR2I( mm( 20 ), mm( 16 ) ) );

    PNS::CycleConflictMode( m_router, VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr );

    std::optional<HEADS_UP_DRAG> drag = HeadsUpDragFromRouter( m_router, false, boardLength(), true );

    BOOST_REQUIRE( drag );
    BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == PNS::CONFLICT_MODE::STOP );
    BOOST_CHECK( m_router.GetDragger()->CurrentMode() == m_settings.Mode() );
    BOOST_CHECK( drag->item == HEADS_UP_DRAG_ITEM::TRACK );
    BOOST_CHECK( drag->routerMode == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );

    // and on round to Ignore, then Walk around
    PNS::CycleConflictMode( m_router, VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr );
    BOOST_CHECK( HeadsUpDragFromRouter( m_router, false, boardLength(), true )->routerMode
                 == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES );

    PNS::CycleConflictMode( m_router, VECTOR2I( mm( 20 ), mm( 16 ) ), nullptr );
    BOOST_CHECK( HeadsUpDragFromRouter( m_router, false, boardLength(), true )->routerMode
                 == HEADS_UP_ROUTER_MODE::WALK_AROUND );
}


BOOST_AUTO_TEST_SUITE_END()

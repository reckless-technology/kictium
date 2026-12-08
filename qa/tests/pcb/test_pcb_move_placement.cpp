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


#include <qa_utils/wx_utils/unit_test_utils.h>

#include <set>

#include <board.h>
#include <footprint.h>
#include <hotkey_defaults.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <tools/pcb_connecting_copper.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_move_placement.h>
#include <widgets/pcb_heads_up_model.h>
#include <widgets/pcb_snap_toggles.h>

BOOST_AUTO_TEST_SUITE( PcbMovePlacement )


namespace
{
BOX2I box( int aLeft, int aTop, int aRight, int aBottom )
{
    return BOX2I( VECTOR2I( aLeft, aTop ), VECTOR2I( aRight - aLeft, aBottom - aTop ) );
}


PUSHABLE_BODY body( const BOX2I& aBox, bool aIsFixed = false )
{
    PUSHABLE_BODY pushable;
    pushable.m_box = aBox;
    pushable.m_isFixed = aIsFixed;
    return pushable;
}


BOX2I shifted( BOX2I aBox, const VECTOR2I& aShift )
{
    aBox.Offset( aShift );
    return aBox;
}
} // namespace


BOOST_AUTO_TEST_CASE( RCyclesIgnoreAvoidPushAndAround )
{
    COMPONENT_PUSH_MODE mode = COMPONENT_PUSH_MODE::IGNORE_OTHERS;

    BOOST_CHECK_EQUAL( ComponentPushModeName( mode ), wxString( "Ignore" ) );
    mode = NextComponentPushMode( mode );
    BOOST_CHECK( mode == COMPONENT_PUSH_MODE::AVOID );
    BOOST_CHECK_EQUAL( ComponentPushModeName( mode ), wxString( "Avoid" ) );
    mode = NextComponentPushMode( mode );
    BOOST_CHECK( mode == COMPONENT_PUSH_MODE::PUSH );
    BOOST_CHECK_EQUAL( ComponentPushModeName( mode ), wxString( "Push" ) );
    mode = NextComponentPushMode( mode );
    BOOST_CHECK( mode == COMPONENT_PUSH_MODE::IGNORE_OTHERS );
}


BOOST_AUTO_TEST_CASE( BoxesThatOnlyTouchDoNotOverlap )
{
    BOOST_CHECK( !BoxesOverlap( box( 0, 0, 10, 10 ), box( 10, 0, 20, 10 ) ) );
    BOOST_CHECK( !BoxesOverlap( box( 0, 0, 10, 10 ), box( 0, 10, 10, 20 ) ) );
    BOOST_CHECK( BoxesOverlap( box( 0, 0, 10, 10 ), box( 9, 9, 20, 20 ) ) );
    BOOST_CHECK( BoxesOverlap( box( 0, 0, 10, 10 ), box( 2, 2, 4, 4 ) ) );
}


BOOST_AUTO_TEST_CASE( AvoidStopsAtContact )
{
    const std::vector<BOX2I> movers = { box( 0, 0, 10, 10 ) };
    const std::vector<BOX2I> others = { box( 30, 0, 40, 10 ) };

    // 50 to the right would end inside the other part; it stops with the edges touching
    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( 50, 0 ) ) == VECTOR2I( 20, 0 ) );

    // A move that stays clear is not touched
    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( 15, 0 ) ) == VECTOR2I( 15, 0 ) );

    // Moving away is free
    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( -50, 0 ) ) == VECTOR2I( -50, 0 ) );
}


BOOST_AUTO_TEST_CASE( AvoidDoesNotTunnelThroughAThinPart )
{
    const std::vector<BOX2I> movers = { box( 0, 0, 10, 10 ) };
    const std::vector<BOX2I> others = { box( 100, -5, 102, 15 ) };

    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( 1000, 0 ) ) == VECTOR2I( 90, 0 ) );
}


BOOST_AUTO_TEST_CASE( AvoidSlidesAlongTheFaceItMet )
{
    const std::vector<BOX2I> movers = { box( 0, 0, 10, 10 ) };
    const std::vector<BOX2I> others = { box( 30, -5, 40, 5 ) };

    // Down far enough that the part has cleared the other's rows before it gets there: the whole move is free
    const VECTOR2I allowed = LimitMovementByAvoid( movers, others, VECTOR2I( 40, 20 ) );

    BOOST_CHECK( !BoxesOverlap( shifted( movers[0], allowed ), others[0] ) );
    BOOST_CHECK_GT( allowed.x, 0 );
    BOOST_CHECK_GT( allowed.y, 0 );

    // Against a wide wall it slides sideways along it
    const std::vector<BOX2I> wall = { box( -100, 20, 100, 30 ) };
    BOOST_CHECK( LimitMovementByAvoid( movers, wall, VECTOR2I( 30, 40 ) ) == VECTOR2I( 30, 10 ) );
}


BOOST_AUTO_TEST_CASE( AvoidLetsAPartThatBeganOverlappingLeave )
{
    const std::vector<BOX2I> movers = { box( 0, 0, 10, 10 ) };
    const std::vector<BOX2I> others = { box( 5, 0, 15, 10 ), box( 100, 0, 110, 10 ) };

    // The part it overlaps is no obstacle; the one ahead still is
    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( 500, 0 ) ) == VECTOR2I( 90, 0 ) );
}


BOOST_AUTO_TEST_CASE( AvoidChecksEveryMovingPart )
{
    // Two parts move together; the second is the one that meets the obstacle
    const std::vector<BOX2I> movers = { box( 0, 0, 10, 10 ), box( 20, 0, 30, 10 ) };
    const std::vector<BOX2I> others = { box( 50, 0, 60, 10 ) };

    BOOST_CHECK( LimitMovementByAvoid( movers, others, VECTOR2I( 100, 0 ) ) == VECTOR2I( 20, 0 ) );
}


BOOST_AUTO_TEST_CASE( PushMovesAPartOutOfTheWayAlongTheMove )
{
    const std::vector<BOX2I>         movers = { box( 20, 0, 30, 10 ) }; // already moved 20 to the right
    const std::vector<PUSHABLE_BODY> others = { body( box( 25, 0, 40, 10 ) ), body( box( 100, 0, 110, 10 ) ) };

    const PUSH_RESULT result = SolvePush( movers, others, VECTOR2I( 20, 0 ) );

    BOOST_REQUIRE( !result.m_isBlocked );
    BOOST_CHECK( result.m_shifts[0] == VECTOR2I( 5, 0 ) ); // the least that clears it
    BOOST_CHECK( result.m_shifts[1] == VECTOR2I( 0, 0 ) ); // a part not in the way stays
    BOOST_CHECK( !BoxesOverlap( movers[0], shifted( others[0].m_box, result.m_shifts[0] ) ) );
}


BOOST_AUTO_TEST_CASE( PushNeverPullsAPartTowardTheMover )
{
    // The part is overlapped mostly on its left, so the least way out is back toward the mover, which is not allowed
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> others = { body( box( 9, 0, 40, 10 ) ) };

    const PUSH_RESULT result = SolvePush( movers, others, VECTOR2I( 10, 0 ) );

    BOOST_REQUIRE( !result.m_isBlocked );
    BOOST_CHECK( result.m_shifts[0] == VECTOR2I( 1, 0 ) );

    // Pushed up, it goes up
    const PUSH_RESULT up = SolvePush( { box( 0, 0, 10, 10 ) }, { body( box( 0, -20, 10, 1 ) ) }, VECTOR2I( 0, -5 ) );
    BOOST_REQUIRE( !up.m_isBlocked );
    BOOST_CHECK( up.m_shifts[0] == VECTOR2I( 0, -1 ) );
}


BOOST_AUTO_TEST_CASE( PushPassesTheShoveOnDownAChain )
{
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> others = { body( box( 8, 0, 18, 10 ) ), body( box( 19, 0, 29, 10 ) ),
                                                body( box( 30, 0, 40, 10 ) ) };

    const PUSH_RESULT result = SolvePush( movers, others, VECTOR2I( 5, 0 ) );

    BOOST_REQUIRE( !result.m_isBlocked );

    std::vector<BOX2I> final;

    for( size_t ii = 0; ii < others.size(); ++ii )
        final.push_back( shifted( others[ii].m_box, result.m_shifts[ii] ) );

    // Nothing overlaps anything, the mover included
    BOOST_CHECK( !BoxesOverlap( movers[0], final[0] ) );

    for( size_t ii = 0; ii < final.size(); ++ii )
    {
        BOOST_CHECK( !BoxesOverlap( movers[0], final[ii] ) );

        for( size_t jj = ii + 1; jj < final.size(); ++jj )
            BOOST_CHECK( !BoxesOverlap( final[ii], final[jj] ) );
    }
}


BOOST_AUTO_TEST_CASE( PushIsBlockedByAFixedPart )
{
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> locked = { body( box( 8, 0, 18, 10 ), true ) };

    BOOST_CHECK( SolvePush( movers, locked, VECTOR2I( 5, 0 ) ).m_isBlocked );

    // ... also at the end of a chain
    const std::vector<PUSHABLE_BODY> chain = { body( box( 8, 0, 18, 10 ) ), body( box( 18, 0, 28, 10 ), true ) };

    BOOST_CHECK( SolvePush( movers, chain, VECTOR2I( 5, 0 ) ).m_isBlocked );
}


BOOST_AUTO_TEST_CASE( PushIsBoundedByTheChainLength )
{
    // A line of parts one after another, longer than the bound: the push does not run on without end
    std::vector<PUSHABLE_BODY> line;

    for( int ii = 0; ii < MAX_PUSH_DEPTH + 4; ++ii )
        line.push_back( body( box( 8 + ii * 10, 0, 18 + ii * 10, 10 ) ) );

    BOOST_CHECK( SolvePush( { box( 0, 0, 10, 10 ) }, line, VECTOR2I( 5, 0 ) ).m_isBlocked );
}


BOOST_AUTO_TEST_CASE( PushLimitsTheMoveToWhatCanBePushed )
{
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> others = { body( box( 100, 0, 110, 10 ), true ) };

    PUSH_RESULT    result;
    const VECTOR2I movement = LimitMovementByPush( movers, others, VECTOR2I( 100, 0 ), result );

    // The locked part is in the way of the full move; some of it can be made
    BOOST_CHECK( !result.m_isBlocked );
    BOOST_CHECK_LT( movement.x, 100 );
    BOOST_CHECK( !BoxesOverlap( shifted( movers[0], movement ), others[0].m_box ) );

    // Boxed in on the move's side at once: no move at all
    const std::vector<PUSHABLE_BODY> wall = { body( box( 10, 0, 20, 10 ), true ) };
    const VECTOR2I                   none = LimitMovementByPush( movers, wall, VECTOR2I( 1, 0 ), result );

    BOOST_CHECK( none == VECTOR2I() || !BoxesOverlap( shifted( movers[0], none ), wall[0].m_box ) );
}


BOOST_AUTO_TEST_CASE( PushDoesNotJumpOverAPartInAFastMove )
{
    // One move of 100 would carry the mover clean over the part; it is pushed on the way instead
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> others = { body( box( 30, 0, 40, 10 ) ) };

    PUSH_RESULT    result;
    const VECTOR2I movement = LimitMovementByPush( movers, others, VECTOR2I( 100, 0 ), result );

    BOOST_CHECK( movement == VECTOR2I( 100, 0 ) );
    BOOST_REQUIRE( !result.m_isBlocked );
    BOOST_CHECK_GT( result.m_shifts[0].x, 0 );

    // Nothing overlaps at the end, and the part was pushed ahead of the mover, not left behind it
    const BOX2I pushed = shifted( others[0].m_box, result.m_shifts[0] );

    BOOST_CHECK( !BoxesOverlap( shifted( movers[0], movement ), pushed ) );
    BOOST_CHECK_GE( pushed.GetLeft(), shifted( movers[0], movement ).GetRight() );
}


BOOST_AUTO_TEST_CASE( PushedPartsAllComeOutOfOneSolve )
{
    // The shifts are for every part at once, so applying them is one step and one undo
    const std::vector<BOX2I>         movers = { box( 0, 0, 10, 10 ) };
    const std::vector<PUSHABLE_BODY> others = { body( box( 8, 0, 18, 10 ) ), body( box( 8, 20, 18, 30 ) ),
                                                body( box( 18, 0, 28, 10 ) ) };

    PUSH_RESULT    result;
    const VECTOR2I movement = LimitMovementByPush( movers, others, VECTOR2I( 5, 0 ), result );

    BOOST_CHECK( movement == VECTOR2I( 5, 0 ) );
    BOOST_REQUIRE_EQUAL( result.m_shifts.size(), others.size() );
    BOOST_CHECK( result.m_shifts[1] == VECTOR2I() );
    BOOST_CHECK( result.m_shifts[0].x > 0 );
    BOOST_CHECK( result.m_shifts[2].x > 0 );
}


BOOST_AUTO_TEST_CASE( TheDisplayNamesThePushMode )
{
    HEADS_UP_MOVE move;
    move.objectCount = 1;
    move.pushMode = COMPONENT_PUSH_MODE::AVOID;

    const std::vector<wxString> lines = BuildHeadsUpMoveLines( move, EDA_UNITS::MM );

    BOOST_REQUIRE_GE( lines.size(), 2u );
    BOOST_CHECK_EQUAL( lines[1], wxString( "Moving [Push : Avoid]" ) );

    // Not shown for a move of anything but footprints, which has no mode
    move.pushMode.reset();

    for( const wxString& line : BuildHeadsUpMoveLines( move, EDA_UNITS::MM ) )
        BOOST_CHECK( !line.Contains( "Push" ) );
}


BOOST_AUTO_TEST_CASE( RIsTheKeyThatCyclesPushingWhileMoving )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    BOOST_CHECK( layer.m_bindings.at( "pcbnew.InteractiveEdit.cycleComponentPushWhileMoving" ).first == 'R' );
    BOOST_CHECK( PCB_ACTIONS::cycleComponentPushWhileMoving.GetScope() == AS_CONTEXT );
}


namespace
{
/// Three parts in a row 10 mm apart, A, B and C, each with one pad on F.Cu, all on one net
struct COPPER_BOARD
{
    COPPER_BOARD()
    {
        net = new NETINFO_ITEM( &board, wxS( "N" ), 1 );
        board.Add( net );

        for( int index = 0; index < 3; ++index )
        {
            FOOTPRINT* footprint = new FOOTPRINT( &board );
            footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( index * 10 ), 0 ) );

            PAD* pad = new PAD( footprint );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
            pad->SetLayerSet( PAD::SMDMask() );
            pad->SetPosition( footprint->GetPosition() );
            pad->SetNet( net );
            footprint->Add( pad );
            board.Add( footprint );
            parts.push_back( footprint );
        }
    }

    PCB_TRACK* track( double aFromMm, double aToMm )
    {
        PCB_TRACK* added = new PCB_TRACK( &board );
        added->SetStart( VECTOR2I( pcbIUScale.mmToIU( aFromMm ), 0 ) );
        added->SetEnd( VECTOR2I( pcbIUScale.mmToIU( aToMm ), 0 ) );
        added->SetLayer( F_Cu );
        added->SetWidth( pcbIUScale.mmToIU( 0.25 ) );
        added->SetNet( net );
        board.Add( added );
        return added;
    }

    BOARD                   board;
    NETINFO_ITEM*           net;
    std::vector<FOOTPRINT*> parts;
};
} // namespace


BOOST_AUTO_TEST_CASE( ShiftTabTakesTheCopperBetweenTheMovingPartsAlong )
{
    COPPER_BOARD fixture;

    // A to B in two segments, and a track on from B to C
    PCB_TRACK* first = fixture.track( 0, 5 );
    PCB_TRACK* second = fixture.track( 5, 10 );
    fixture.board.BuildConnectivity();

    const std::set<const FOOTPRINT*> aAndB = { fixture.parts[0], fixture.parts[1] };
    const std::vector<PCB_TRACK*>    joining = ConnectingCopper( fixture.board, aAndB );

    BOOST_REQUIRE_EQUAL( joining.size(), 2u );
    BOOST_CHECK( std::find( joining.begin(), joining.end(), first ) != joining.end() );
    BOOST_CHECK( std::find( joining.begin(), joining.end(), second ) != joining.end() );

    // One part alone has nothing it is joined to
    BOOST_CHECK( ConnectingCopper( fixture.board, { fixture.parts[0] } ).empty() );
}


BOOST_AUTO_TEST_CASE( ABranchToAPartThatStaysIsLeftWhereItIs )
{
    COPPER_BOARD fixture;

    PCB_TRACK* between = fixture.track( 0, 10 ); // A to B
    PCB_TRACK* onward = fixture.track( 10, 20 ); // on from B to C, which does not move
    fixture.board.BuildConnectivity();

    const std::vector<PCB_TRACK*> joining = ConnectingCopper( fixture.board, { fixture.parts[0], fixture.parts[1] } );

    BOOST_REQUIRE_EQUAL( joining.size(), 1u );
    BOOST_CHECK( joining[0] == between );

    // All three moving, the way from A to C goes through both
    const std::vector<PCB_TRACK*> all =
            ConnectingCopper( fixture.board, { fixture.parts[0], fixture.parts[1], fixture.parts[2] } );

    BOOST_CHECK_EQUAL( all.size(), 2u );
    BOOST_CHECK( std::find( all.begin(), all.end(), onward ) != all.end() );
}


BOOST_AUTO_TEST_CASE( TheDisplayHasNoSnapLineWhileCtrlSuspendsSnapping )
{
    HEADS_UP_STATE state;
    state.isSnapEnabled = true;
    state.move = HEADS_UP_MOVE();
    state.move->objectCount = 1;

    const auto hasSnapLine = [&]()
    {
        for( const HEADS_UP_LINE& line : BuildHeadsUpLines( state ) )
        {
            if( line.text.StartsWith( "Grid" ) )
                return true;
        }

        return false;
    };

    BOOST_CHECK( hasSnapLine() );
    state.move->isSnapSuspended = true;
    BOOST_CHECK( !hasSnapLine() );
}


BOOST_AUTO_TEST_CASE( CtrlEOpensTheSnapToggles )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    BOOST_CHECK( layer.m_bindings.at( "pcbnew.InteractiveEdit.snapOptionsWhileMoving" ).first == MD_CTRL + 'E' );
    BOOST_CHECK( PCB_ACTIONS::snapOptionsWhileMoving.GetScope() == AS_CONTEXT );
}


BOOST_AUTO_TEST_CASE( SnapTogglesAreAltiumsInOrderWithTheUnsupportedOnesDisabled )
{
    const std::vector<SNAP_TOGGLE>& toggles = SnapToggles();

    BOOST_REQUIRE_EQUAL( toggles.size(), 16u );
    BOOST_CHECK_EQUAL( toggles.front().m_label, wxString( "Grids" ) );
    BOOST_CHECK_EQUAL( toggles.back().m_label, wxString( "3D Body Snap Points" ) );

    int supported = 0;

    for( const SNAP_TOGGLE& toggle : toggles )
    {
        supported += toggle.m_isSupported;

        // A toggle that cannot be switched says why
        BOOST_CHECK( toggle.m_isSupported || !toggle.m_unsupportedReason.IsEmpty() );
    }

    BOOST_CHECK_EQUAL( supported, 6 );
}


BOOST_AUTO_TEST_CASE( TheTogglesStartAsAltiumsDo )
{
    const std::set<SNAP_TOGGLE_ID> on = { SNAP_TOGGLE_ID::GRIDS,       SNAP_TOGGLE_ID::TRACK_VERTICES,
                                          SNAP_TOGGLE_ID::ARC_CENTERS, SNAP_TOGGLE_ID::INTERSECTIONS,
                                          SNAP_TOGGLE_ID::PAD_CENTERS, SNAP_TOGGLE_ID::VIA_CENTERS,
                                          SNAP_TOGGLE_ID::REGIONS };

    for( const SNAP_TOGGLE& toggle : SnapToggles() )
        BOOST_CHECK_MESSAGE( toggle.m_isOnByDefault == ( on.count( toggle.m_id ) > 0 ), toggle.m_label );

    // The ones wired to KiCad's snapping start on or off with its settings, which are Altium's but for Track Lines
    // (the one Tracks setting that Track Vertices has) and Board Shape (magnetic graphics, off)
    SNAP_TOGGLE_SETTINGS settings;
    settings.m_magnetic.pads = MAGNETIC_OPTIONS::CAPTURE_ALWAYS;
    settings.m_magnetic.tracks = MAGNETIC_OPTIONS::CAPTURE_ALWAYS;
    settings.m_magnetic.graphics = false;

    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::GRIDS, settings ) );
    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::PAD_CENTERS, settings ) );
    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::TRACK_VERTICES, settings ) );
    BOOST_CHECK( !IsSnapToggleOn( SNAP_TOGGLE_ID::BOARD_SHAPE, settings ) );
}


BOOST_AUTO_TEST_CASE( SupportedTogglesSwitchKiCadsSnapping )
{
    SNAP_TOGGLE_SETTINGS settings;
    settings.m_magnetic.pads = MAGNETIC_OPTIONS::CAPTURE_ALWAYS;

    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::GRIDS, settings ) );
    BOOST_CHECK( IsSnapToggleOn( SNAP_TOGGLE_ID::PAD_CENTERS, settings ) );

    BOOST_CHECK( SetSnapToggle( SNAP_TOGGLE_ID::PAD_CENTERS, false, settings ) );
    BOOST_CHECK( settings.m_magnetic.pads == MAGNETIC_OPTIONS::NO_EFFECT );
    BOOST_CHECK( !IsSnapToggleOn( SNAP_TOGGLE_ID::PAD_CENTERS, settings ) );

    BOOST_CHECK( SetSnapToggle( SNAP_TOGGLE_ID::GRIDS, false, settings ) );
    BOOST_CHECK( !settings.m_isGridSnapping );

    BOOST_CHECK( SetSnapToggle( SNAP_TOGGLE_ID::BOARD_SHAPE, true, settings ) );
    BOOST_CHECK( settings.m_magnetic.graphics );

    // Track vertices and track lines are the one Tracks setting
    BOOST_CHECK( SetSnapToggle( SNAP_TOGGLE_ID::TRACK_LINES, false, settings ) );
    BOOST_CHECK( !IsSnapToggleOn( SNAP_TOGGLE_ID::TRACK_VERTICES, settings ) );

    // One KiCad has no equivalent of changes nothing
    const SNAP_TOGGLE_SETTINGS before = settings;

    BOOST_CHECK( !SetSnapToggle( SNAP_TOGGLE_ID::ARC_CENTERS, true, settings ) );
    BOOST_CHECK( !IsSnapToggleOn( SNAP_TOGGLE_ID::ARC_CENTERS, settings ) );
    BOOST_CHECK( settings.m_magnetic.pads == before.m_magnetic.pads
                 && settings.m_isGridSnapping == before.m_isGridSnapping );
}


BOOST_AUTO_TEST_SUITE_END()

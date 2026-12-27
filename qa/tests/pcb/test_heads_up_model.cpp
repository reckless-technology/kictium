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
 * @file test_heads_up_model.cpp
 * The heads-up display of the Altium-style (design note, #pcb-views) without a window: what it says for a
 * state, in each unit; its routing line from the router's own settings; the delta after a local origin reset; the item
 * under a point; its setting; and the actions and keys behind Shift+H, Shift+G and Insert.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <list>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <base_units.h>
#include <board.h>
#include <footprint.h>
#include <hotkey_defaults.h>
#include <io/io_mgr.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_io/pcb_io.h>
#include <pcb_io/pcb_io_mgr.h>
#include <pcb_screen.h>
#include <pcb_track.h>
#include <pcbnew_settings.h>
#include <settings/json_settings_internals.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <hotkeys_basic.h>
#include <tool/tool_event.h>
#include <tools/pcb_actions.h>
#include <view/view.h>
#include <widgets/pcb_heads_up_model.h>
#include <zone.h>

#include <router/pns_itemset.h>
#include <router/pns_line.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>


namespace
{
HEADS_UP_STATE sampleState( EDA_UNITS aUnits )
{
    HEADS_UP_STATE state;

    state.units = aUnits;
    state.cursor = VECTOR2D( pcbIUScale.mmToIU( 25.4 ), pcbIUScale.mmToIU( -12.7 ) );
    state.delta = VECTOR2D( pcbIUScale.mmToIU( 2.54 ), pcbIUScale.mmToIU( 5.08 ) );
    state.layerName = wxS( "F.Cu" );
    state.gridX = pcbIUScale.mmToIU( 1.27 );
    state.gridY = pcbIUScale.mmToIU( 1.27 );
    state.isSnapEnabled = true;
    state.item.netName = wxS( "GND" );
    state.item.reference = wxS( "U3" );

    return state;
}
} // namespace


BOOST_AUTO_TEST_SUITE( HeadsUpModel )


BOOST_AUTO_TEST_CASE( TheLinesSayEachThingTheNoteListsInMillimeters )
{
    const std::vector<HEADS_UP_LINE> lines = BuildHeadsUpLines( sampleState( EDA_UNITS::MM ) );

    BOOST_REQUIRE_EQUAL( lines.size(), 5u );
    BOOST_CHECK_EQUAL( lines[0].text, wxS( "X 25.4000  Y -12.7000 mm" ) );
    BOOST_CHECK_EQUAL( lines[1].text, wxS( "dX 2.5400  dY 5.0800  dist 5.6796 mm" ) );
    BOOST_CHECK_EQUAL( lines[2].text, wxS( "Layer F.Cu" ) );
    BOOST_CHECK( lines[2].isLayerLine );
    BOOST_CHECK_EQUAL( lines[3].text, wxS( "Grid 1.2700 mm, snap on" ) );
    BOOST_CHECK_EQUAL( lines[4].text, wxS( "Net GND  Ref U3" ) );
}


BOOST_AUTO_TEST_CASE( TheSameStateReadsInMilsAndInches )
{
    const std::vector<HEADS_UP_LINE> mils = BuildHeadsUpLines( sampleState( EDA_UNITS::MILS ) );

    BOOST_CHECK_EQUAL( mils[0].text, wxS( "X 1000.00  Y -500.00 mils" ) );
    BOOST_CHECK_EQUAL( mils[3].text, wxS( "Grid 50.00 mils, snap on" ) );

    const std::vector<HEADS_UP_LINE> inches = BuildHeadsUpLines( sampleState( EDA_UNITS::INCH ) );

    BOOST_CHECK_EQUAL( inches[0].text, wxS( "X 1.0000  Y -0.5000 in" ) );
    BOOST_CHECK_EQUAL( inches[3].text, wxS( "Grid 0.0500 in, snap on" ) );
}


BOOST_AUTO_TEST_CASE( UnitsAreKiCadsOwnFormatting )
{
    // The display adds nothing of its own to a number: it is the status bar's message text for the same value
    for( EDA_UNITS units : { EDA_UNITS::MM, EDA_UNITS::MILS, EDA_UNITS::INCH } )
    {
        HEADS_UP_STATE state = sampleState( units );
        state.cursor = VECTOR2D( 123457, 7654321 );

        const wxString expected = wxString::Format(
                wxS( "X %s  Y %s %s" ), EDA_UNIT_UTILS::UI::MessageTextFromValue( pcbIUScale, units, 123457.0, false ),
                EDA_UNIT_UTILS::UI::MessageTextFromValue( pcbIUScale, units, 7654321.0, false ),
                EDA_UNIT_UTILS::GetLabel( units ) );

        BOOST_CHECK_EQUAL( BuildHeadsUpLines( state )[0].text, expected );
    }
}


BOOST_AUTO_TEST_CASE( NothingUnderTheCursorShowsDashes )
{
    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );
    state.item = HEADS_UP_ITEM();

    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state )[4].text, wxS( "Net -  Ref -" ) );
}


BOOST_AUTO_TEST_CASE( AGridThatIsNotSquareSaysBothSides )
{
    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );
    state.gridY = pcbIUScale.mmToIU( 0.5 );
    state.isSnapEnabled = false;

    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state )[3].text, wxS( "Grid 1.2700 x 0.5000 mm, snap off" ) );
}


BOOST_AUTO_TEST_CASE( TheRoutingLinesComeLastAndOnlyWhileRouting )
{
    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );

    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state ).size(), 5u );

    state.route = HEADS_UP_ROUTE();

    const std::vector<HEADS_UP_LINE> lines = BuildHeadsUpLines( state );
    const std::vector<wxString>      rows = BuildHeadsUpRouteLines( *state.route, EDA_UNITS::MM );

    // The modes line is wrapped at commas into rows that fit, and the rows say all of it; the net length and the track
    // being laid are the last row, on a line of their own
    BOOST_REQUIRE_GT( rows.size(), 1u );
    BOOST_REQUIRE_EQUAL( lines.size(), 5u + rows.size() );

    for( size_t row = 0; row < rows.size(); row++ )
        BOOST_CHECK_EQUAL( lines[5 + row].text, rows[row] );

    for( size_t row = 0; row + 1 < rows.size(); row++ )
        BOOST_CHECK_LE( static_cast<int>( rows[row].length() ), HEADS_UP_ROUTE_ROW_CHARACTERS );

    BOOST_CHECK( rows.back().StartsWith( wxS( "Net Length(" ) ) );
}


BOOST_AUTO_TEST_CASE( TheDragLinesSayWhatIsDraggedHowWhetherItIsLegalAndTheNetsLength )
{
    HEADS_UP_DRAG drag;
    drag.netName = wxS( "SIG" );
    drag.netLength = pcbIUScale.mmToIU( 31.5 );

    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0], wxS( "Drag Track 45-degree:Shove, Legal" ) );
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[1], wxS( "Net Length(SIG) = 31.5000 mm" ) );

    drag.item = HEADS_UP_DRAG_ITEM::CORNER;
    drag.routerMode = HEADS_UP_ROUTER_MODE::WALK_AROUND;
    drag.result = HEADS_UP_DRAG_RESULT::HELD;
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0],
                       wxS( "Drag Corner 45-degree:Walk around, Held at the last legal place" ) );

    drag.item = HEADS_UP_DRAG_ITEM::VIA;
    drag.isFreeAngle = true;
    drag.routerMode = HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS;
    drag.result = HEADS_UP_DRAG_RESULT::VIOLATION;
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0],
                       wxS( "Drag Via Free-angle:Highlight collisions, Violates DRC" ) );

    drag.result = HEADS_UP_DRAG_RESULT::BLOCKED;
    BOOST_CHECK( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0].EndsWith( wxS( ", Cannot be put down here" ) ) );

    drag.result = HEADS_UP_DRAG_RESULT::VIOLATION_FORCIBLE;
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0],
                       wxS( "Drag Via Free-angle:Highlight collisions, Violates DRC, " )
                               + KeyNameFromKeyCode( MD_CTRL + PSEUDO_WXK_CLICK ) + wxS( " puts it down" ) );

    drag.result = HEADS_UP_DRAG_RESULT::VIOLATION_PUT_DOWN;
    BOOST_CHECK(
            BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0].EndsWith( wxS( ", Violates DRC, a click puts it down" ) ) );

    drag.item = HEADS_UP_DRAG_ITEM::ARC;
    BOOST_CHECK( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0].StartsWith( wxS( "Drag Arc " ) ) );

    drag.item = HEADS_UP_DRAG_ITEM::SEVERAL;
    BOOST_CHECK( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[0].StartsWith( wxS( "Drag Tracks " ) ) );

    // In the user's units, and the length gauge (Shift+G) hides the length and keeps the net
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MILS )[1], wxS( "Net Length(SIG) = 1240.16 mils" ) );

    drag.isLengthGaugeShown = false;
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[1], wxS( "Net(SIG)" ) );

    drag.netName.clear();
    BOOST_CHECK_EQUAL( BuildHeadsUpDragLines( drag, EDA_UNITS::MM )[1], wxS( "Net(-)" ) );
}


BOOST_AUTO_TEST_CASE( TheDragLinesComeLastAndOnlyWhileDragging )
{
    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );

    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state ).size(), 5u );

    state.drag = HEADS_UP_DRAG();

    const std::vector<HEADS_UP_LINE> lines = BuildHeadsUpLines( state );
    const std::vector<wxString>      rows = BuildHeadsUpDragLines( *state.drag, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( rows.size(), 2u );
    BOOST_REQUIRE_EQUAL( lines.size(), 7u );
    BOOST_CHECK_EQUAL( lines[5].text, rows[0] );
    BOOST_CHECK_EQUAL( lines[6].text, rows[1] );

    // A different drag is a different state, so the window repaints for it
    HEADS_UP_STATE moved = state;
    moved.drag->netLength += 1;
    BOOST_CHECK( !( moved == state ) );

    state.drag.reset();
    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state ).size(), 5u );
}


BOOST_AUTO_TEST_CASE( TheDragSaysWhatItHoldsHowItTreatsCollisionsAndWhetherItCanBePutDown )
{
    // What the dragger took, with or without the free-angle flag
    BOOST_CHECK( HeadsUpDragItem( PNS::DM_SEGMENT ) == HEADS_UP_DRAG_ITEM::TRACK );
    BOOST_CHECK( HeadsUpDragItem( PNS::DM_CORNER | PNS::DM_FREE_ANGLE ) == HEADS_UP_DRAG_ITEM::CORNER );
    BOOST_CHECK( HeadsUpDragItem( PNS::DM_ARC ) == HEADS_UP_DRAG_ITEM::ARC );
    BOOST_CHECK( HeadsUpDragItem( PNS::DM_VIA ) == HEADS_UP_DRAG_ITEM::VIA );
    BOOST_CHECK( HeadsUpDragItem( PNS::DM_ANY ) == HEADS_UP_DRAG_ITEM::SEVERAL );

    // The router's mode, unless the drag is free-angle or was forced to highlight collisions
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_Shove, false, false ) == HEADS_UP_ROUTER_MODE::SHOVE );

    // Highlighting by its mode with violations allowed is Ignore obstacles, free angle or not; the flag means nothing
    // to the other modes, nor to a drag forced to highlight in them
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_MarkObstacles, false, false, true )
                 == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_MarkObstacles, true, false, true )
                 == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_Shove, false, true, true )
                 == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_Walkaround, false, false ) == HEADS_UP_ROUTER_MODE::WALK_AROUND );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_MarkObstacles, false, false )
                 == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_Shove, true, false ) == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK( HeadsUpDragRouterMode( PNS::RM_Walkaround, false, true )
                 == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );

    // What a click does, as each dragger's FixRoute decides it
    using R = HEADS_UP_DRAG_RESULT;
    const HEADS_UP_DRAGGER     one = HEADS_UP_DRAGGER::SINGLE;
    const HEADS_UP_DRAGGER     several = HEADS_UP_DRAGGER::SEVERAL;
    const HEADS_UP_ROUTER_MODE shove = HEADS_UP_ROUTER_MODE::SHOVE;
    const HEADS_UP_ROUTER_MODE walk = HEADS_UP_ROUTER_MODE::WALK_AROUND;
    const HEADS_UP_ROUTER_MODE highlight = HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS;

    // A legal step is put down where it is, by either dragger; with a collision, the router is allowing a violation
    BOOST_CHECK( HeadsUpDragResult( one, true, false, false, shove, false ) == R::LEGAL );
    BOOST_CHECK( HeadsUpDragResult( several, true, false, false, walk, false ) == R::LEGAL );
    BOOST_CHECK( HeadsUpDragResult( one, true, true, false, highlight, true ) == R::VIOLATION_PUT_DOWN );

    // One item: forced, only Ctrl+click; highlighting, nothing; shoving or walking around, the last legal place
    BOOST_CHECK( HeadsUpDragResult( one, false, false, true, highlight, false ) == R::VIOLATION_FORCIBLE );
    BOOST_CHECK( HeadsUpDragResult( one, false, false, false, highlight, false ) == R::VIOLATION );
    BOOST_CHECK( HeadsUpDragResult( one, false, false, false, shove, false ) == R::HELD );
    BOOST_CHECK( HeadsUpDragResult( one, false, false, false, walk, false ) == R::HELD );

    // Several segments: nothing unless violations are allowed
    BOOST_CHECK( HeadsUpDragResult( several, false, false, false, highlight, false ) == R::VIOLATION );
    BOOST_CHECK( HeadsUpDragResult( several, false, false, false, highlight, true ) == R::VIOLATION_PUT_DOWN );
    BOOST_CHECK( HeadsUpDragResult( several, false, false, false, shove, false ) == R::BLOCKED );
    BOOST_CHECK( HeadsUpDragResult( several, false, false, false, walk, false ) == R::BLOCKED );
}


BOOST_AUTO_TEST_CASE( AWrappedLineBreaksOnlyAfterACommaAndKeepsALongPartWhole )
{
    const std::vector<wxString> rows = WrapAtCommas( wxS( "aaaa, bbbb, cccc, dddd" ), 11 );

    BOOST_REQUIRE_EQUAL( rows.size(), 2u );
    BOOST_CHECK_EQUAL( rows[0], wxS( "aaaa, bbbb," ) );
    BOOST_CHECK_EQUAL( rows[1], wxS( "cccc, dddd" ) );

    // A part wider than a row sits on a row of its own, unbroken
    const std::vector<wxString> longPart = WrapAtCommas( wxS( "a, bbbbbbbbbbbbbbbbbbbb, c" ), 8 );

    BOOST_REQUIRE_EQUAL( longPart.size(), 3u );
    BOOST_CHECK_EQUAL( longPart[1], wxS( "bbbbbbbbbbbbbbbbbbbb," ) );

    BOOST_CHECK( WrapAtCommas( wxS( "" ), 10 ).empty() );
    BOOST_CHECK_EQUAL( WrapAtCommas( wxS( "no commas at all" ), 4 ).size(), 1u );
}


namespace
{
/// The routing lines, the modes line wrapped back into one
wxString joinedModesLine( const HEADS_UP_ROUTE& aRoute )
{
    std::vector<wxString> rows = BuildHeadsUpRouteLines( aRoute, EDA_UNITS::MM );
    rows.pop_back();

    wxString joined;

    for( const wxString& row : rows )
        joined += ( joined.IsEmpty() ? wxS( "" ) : wxS( " " ) ) + row;

    return joined;
}

HEADS_UP_ROUTE routeFrom( const PNS::ROUTING_SETTINGS& aSettings, const PNS::SIZES_SETTINGS& aSizes,
                          bool                  aIsDiffPair = false,
                          HEADS_UP_WIDTH_SOURCE aWidthSource = HEADS_UP_WIDTH_SOURCE::NET_CLASS,
                          HEADS_UP_WIDTH_SOURCE aViaSizeSource = HEADS_UP_WIDTH_SOURCE::NET_CLASS,
                          const wxString& aLayerTo = wxS( "B.Cu" ), long long aRoutedNetLength = 0,
                          HEADS_UP_ROUTE_LENGTHS aLengths = {}, bool aIsLengthGaugeShown = true )
{
    return HeadsUpRouteFromRouter( aSettings, aSizes, aIsDiffPair, aWidthSource, aViaSizeSource, wxS( "F.Cu" ),
                                   aLayerTo, wxS( "GND" ), aRoutedNetLength, aLengths, aIsLengthGaugeShown );
}
} // namespace


BOOST_AUTO_TEST_CASE( TheRoutingLinesAreBuiltFromTheRoutersOwnSettings )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    settings.SetFreeAngleMode( false );
    settings.SetCornerMode( DIRECTION_45::CORNER_MODE::ROUNDED_45 );
    settings.SetMode( PNS::PNS_MODE::RM_Walkaround );
    settings.SetOptimizerEffort( PNS::OE_FULL );

    PNS::SIZES_SETTINGS sizes;
    sizes.SetTrackWidth( pcbIUScale.mmToIU( 0.25 ) );
    sizes.SetViaDiameter( pcbIUScale.mmToIU( 0.8 ) );
    sizes.SetViaDrill( pcbIUScale.mmToIU( 0.4 ) );
    sizes.SetDiffPairWidth( pcbIUScale.mmToIU( 0.15 ) );

    // The net is 10 mm long before this route, which has laid 2.5 mm so far and is 1.5 mm on its last segment
    HEADS_UP_ROUTE_LENGTHS lengths;
    lengths.laid = pcbIUScale.mmToIU( 2.5 );
    lengths.segment = pcbIUScale.mmToIU( 1.5 );

    const HEADS_UP_ROUTE route =
            routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::NET_CLASS, HEADS_UP_WIDTH_SOURCE::USER,
                       wxS( "B.Cu" ), pcbIUScale.mmToIU( 10 ), lengths );

    BOOST_CHECK( route.cornerMode == HEADS_UP_CORNER_MODE::ROUNDED_45 );
    BOOST_CHECK( route.routerMode == HEADS_UP_ROUTER_MODE::WALK_AROUND );
    BOOST_CHECK( route.gloss == HEADS_UP_GLOSS::STRONG );
    BOOST_CHECK( route.viaType == HEADS_UP_VIA_TYPE::THROUGH );
    BOOST_CHECK_EQUAL( route.trackWidth, pcbIUScale.mmToIU( 0.25 ) );
    BOOST_CHECK_EQUAL( route.netLength, pcbIUScale.mmToIU( 12.5 ) );

    const std::vector<wxString> rows = BuildHeadsUpRouteLines( route, EDA_UNITS::MM );

    // Corner and conflict mode, the sources, the via span and the gloss; then the net length and the track
    BOOST_CHECK_EQUAL( joinedModesLine( route ),
                       wxS( "Track 45-degree rounded:Walk around, look-ahead off, [Width From: Net Class], "
                            "[Via-Size From: User Choice], [Thru F.Cu:B.Cu], Gloss: Strong" ) );
    BOOST_CHECK_EQUAL( rows.back(), wxS( "Net Length(GND) = 12.5000 mm  Track[0.2500 mm x 1.5000 mm]" ) );

    // The look-ahead is the router's fix-all-segments the other way round, and a session's choice shows at once
    BOOST_CHECK( !route.isLookAheadOn );

    settings.ToggleSessionFixAllSegments();

    BOOST_CHECK( routeFrom( settings, sizes ).isLookAheadOn );
    BOOST_CHECK(
            joinedModesLine( routeFrom( settings, sizes ) ).Contains( wxS( "Walk around, look-ahead on, [Width" ) ) );
}


BOOST_AUTO_TEST_CASE( ADifferentialPairSaysItsGapAndWhereItCameFrom )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;
    sizes.SetTrackWidth( pcbIUScale.mmToIU( 0.25 ) );
    sizes.SetDiffPairWidth( pcbIUScale.mmToIU( 0.15 ) );
    sizes.SetDiffPairGap( pcbIUScale.mmToIU( 0.18 ) );

    const HEADS_UP_ROUTE netClass = routeFrom( settings, sizes, true, HEADS_UP_WIDTH_SOURCE::NET_CLASS );
    const HEADS_UP_ROUTE user = routeFrom( settings, sizes, true, HEADS_UP_WIDTH_SOURCE::USER );

    BOOST_CHECK( netClass.isDiffPair );
    BOOST_CHECK_EQUAL( netClass.diffPairGap, pcbIUScale.mmToIU( 0.18 ) );
    BOOST_CHECK( joinedModesLine( netClass ).Contains( wxS( "[Gap 0.1800 mm From: Net Class]" ) ) );
    BOOST_CHECK( joinedModesLine( user ).Contains( wxS( "[Gap 0.1800 mm From: User Choice]" ) ) );

    // A single track says nothing of a gap
    BOOST_CHECK( !routeFrom( settings, sizes ).isDiffPair );
    BOOST_CHECK( !joinedModesLine( routeFrom( settings, sizes ) ).Contains( wxS( "Gap" ) ) );
}


BOOST_AUTO_TEST_CASE( TheLengthGaugeHidesTheNetLengthAndKeepsTheTrack )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;
    sizes.SetTrackWidth( pcbIUScale.mmToIU( 0.2 ) );

    const HEADS_UP_ROUTE shown = routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::NET_CLASS,
                                            HEADS_UP_WIDTH_SOURCE::NET_CLASS, wxS( "B.Cu" ), 0, {}, true );
    const HEADS_UP_ROUTE hidden = routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::NET_CLASS,
                                             HEADS_UP_WIDTH_SOURCE::NET_CLASS, wxS( "B.Cu" ), 0, {}, false );

    BOOST_CHECK( BuildHeadsUpRouteLines( shown, EDA_UNITS::MM ).back().StartsWith( wxS( "Net Length(GND)" ) ) );
    BOOST_CHECK_EQUAL( BuildHeadsUpRouteLines( hidden, EDA_UNITS::MM ).back(), wxS( "Track[0.2000 mm x 0.0000 mm]" ) );

    // The modes line is the same either way
    BOOST_CHECK_EQUAL( joinedModesLine( shown ), joinedModesLine( hidden ) );
}


BOOST_AUTO_TEST_CASE( TheRoutingLinesFollowEachModeSourceViaAndGloss )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;
    sizes.SetTrackWidth( pcbIUScale.mmToIU( 0.2 ) );
    sizes.SetDiffPairWidth( pcbIUScale.mmToIU( 0.1 ) );

    settings.SetMode( PNS::PNS_MODE::RM_Shove );
    settings.SetCornerMode( DIRECTION_45::CORNER_MODE::MITERED_90 );
    settings.SetOptimizerEffort( PNS::OE_LOW );
    sizes.SetViaType( VIATYPE::MICROVIA );

    HEADS_UP_ROUTE route = routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::USER, HEADS_UP_WIDTH_SOURCE::USER,
                                      wxS( "F.Cu" ) );

    BOOST_CHECK( route.routerMode == HEADS_UP_ROUTER_MODE::SHOVE );
    BOOST_CHECK( route.cornerMode == HEADS_UP_CORNER_MODE::MITERED_90 );
    BOOST_CHECK( route.gloss == HEADS_UP_GLOSS::OFF );
    BOOST_CHECK( route.viaType == HEADS_UP_VIA_TYPE::MICRO );

    // One layer on both ends is said once
    const wxString modes = joinedModesLine( route );

    BOOST_CHECK( modes.StartsWith( wxS( "Track 90-degree:Shove," ) ) );
    BOOST_CHECK( modes.Contains( wxS( "[Width From: User Choice]" ) ) );
    BOOST_CHECK( modes.Contains( wxS( "[Via-Size From: User Choice]" ) ) );
    BOOST_CHECK( modes.Contains( wxS( "[Micro F.Cu]" ) ) );
    BOOST_CHECK( modes.EndsWith( wxS( "Gloss: Off" ) ) );

    settings.SetMode( PNS::PNS_MODE::RM_MarkObstacles );
    settings.SetFreeAngleMode( true );
    settings.SetOptimizerEffort( PNS::OE_MEDIUM );
    sizes.SetViaType( VIATYPE::BLIND );

    route = routeFrom( settings, sizes, true, HEADS_UP_WIDTH_SOURCE::CUSTOM, HEADS_UP_WIDTH_SOURCE::CUSTOM );

    // A free-angle route is a mode of its own whatever the corner mode says, and a pair is as wide as the pair
    BOOST_CHECK( route.cornerMode == HEADS_UP_CORNER_MODE::FREE_ANGLE );
    BOOST_CHECK( route.routerMode == HEADS_UP_ROUTER_MODE::HIGHLIGHT_COLLISIONS );
    BOOST_CHECK_EQUAL( route.trackWidth, pcbIUScale.mmToIU( 0.1 ) );
    BOOST_CHECK( joinedModesLine( route ).Contains( wxS( "[Width From: Custom]" ) ) );
    BOOST_CHECK( joinedModesLine( route ).Contains( wxS( "[Blind F.Cu:B.Cu]" ) ) );
    BOOST_CHECK( joinedModesLine( route ).EndsWith( wxS( "Gloss: Weak" ) ) );

    // Highlighting collisions with violations allowed is Shift+R's Ignore, and the line names it (R1)
    settings.SetAllowDRCViolations( true );
    route = routeFrom( settings, sizes, true, HEADS_UP_WIDTH_SOURCE::CUSTOM, HEADS_UP_WIDTH_SOURCE::CUSTOM );
    BOOST_CHECK( route.routerMode == HEADS_UP_ROUTER_MODE::IGNORE_OBSTACLES );
    BOOST_CHECK( joinedModesLine( route ).StartsWith( wxS( "Track Free-angle:Ignore obstacles," ) ) );
}


// A blind via and a buried one are named apart, as `6` steps between them (#528): a buried via is not a through one
BOOST_AUTO_TEST_CASE( BlindAndBuriedViasAreNamedApart )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;

    sizes.SetViaType( VIATYPE::BLIND );
    HEADS_UP_ROUTE blind = routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::USER, HEADS_UP_WIDTH_SOURCE::USER,
                                      wxS( "In1.Cu" ) );

    sizes.SetViaType( VIATYPE::BURIED );
    HEADS_UP_ROUTE buried = routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::USER, HEADS_UP_WIDTH_SOURCE::USER,
                                       wxS( "In1.Cu" ) );

    BOOST_CHECK( blind.viaType == HEADS_UP_VIA_TYPE::BLIND );
    BOOST_CHECK( buried.viaType == HEADS_UP_VIA_TYPE::BURIED );
    BOOST_CHECK( joinedModesLine( blind ).Contains( wxS( "[Blind F.Cu:In1.Cu]" ) ) );
    BOOST_CHECK( joinedModesLine( buried ).Contains( wxS( "[Buried F.Cu:In1.Cu]" ) ) );
}


BOOST_AUTO_TEST_CASE( TheGlossKeyStepsTheOptimizerEffortOffWeakStrongAndRound )
{
    PNS::PNS_OPTIMIZATION_EFFORT effort = PNS::OE_LOW;

    BOOST_CHECK( HeadsUpGlossFromEffort( effort ) == HEADS_UP_GLOSS::OFF );

    effort = NextGlossEffort( effort );
    BOOST_CHECK( effort == PNS::OE_MEDIUM );
    BOOST_CHECK( HeadsUpGlossFromEffort( effort ) == HEADS_UP_GLOSS::WEAK );

    effort = NextGlossEffort( effort );
    BOOST_CHECK( effort == PNS::OE_FULL );
    BOOST_CHECK( HeadsUpGlossFromEffort( effort ) == HEADS_UP_GLOSS::STRONG );

    effort = NextGlossEffort( effort );
    BOOST_CHECK( effort == PNS::OE_LOW );

    // The step is on the router's own setting, which the heads-up line reads
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;

    settings.SetOptimizerEffort( PNS::OE_MEDIUM );
    settings.SetOptimizerEffort( NextGlossEffort( settings.OptimizerEffort() ) );

    BOOST_CHECK( routeFrom( settings, sizes ).gloss == HEADS_UP_GLOSS::STRONG );

    for( HEADS_UP_GLOSS gloss : { HEADS_UP_GLOSS::OFF, HEADS_UP_GLOSS::WEAK, HEADS_UP_GLOSS::STRONG } )
        BOOST_CHECK( HeadsUpGlossFromEffort( EffortFromHeadsUpGloss( gloss ) ) == gloss );
}


BOOST_AUTO_TEST_CASE( TheRouteLengthsAreTheTraceAndItsLastSegment )
{
    // Nothing being laid
    BOOST_CHECK_EQUAL( HeadsUpRouteLengths( PNS::ITEM_SET() ).laid, 0 );
    BOOST_CHECK_EQUAL( HeadsUpRouteLengths( PNS::ITEM_SET() ).segment, 0 );

    // Two segments, 3 mm and 4 mm: the trace is 7 mm and the one on the cursor 4 mm
    PNS::LINE line;
    line.SetWidth( pcbIUScale.mmToIU( 0.2 ) );
    line.SetShape( SHAPE_LINE_CHAIN( { VECTOR2I( 0, 0 ), VECTOR2I( pcbIUScale.mmToIU( 3 ), 0 ),
                                       VECTOR2I( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( 4 ) ) } ) );

    PNS::ITEM_SET traces( &line );

    const HEADS_UP_ROUTE_LENGTHS lengths = HeadsUpRouteLengths( traces );

    BOOST_CHECK_EQUAL( lengths.laid, pcbIUScale.mmToIU( 7 ) );
    BOOST_CHECK_EQUAL( lengths.segment, pcbIUScale.mmToIU( 4 ) );

    // The net's length on the heads-up line is what the board held plus the trace being laid
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS::SIZES_SETTINGS   sizes;

    const HEADS_UP_ROUTE route =
            routeFrom( settings, sizes, false, HEADS_UP_WIDTH_SOURCE::NET_CLASS, HEADS_UP_WIDTH_SOURCE::NET_CLASS,
                       wxS( "B.Cu" ), pcbIUScale.mmToIU( 20 ), lengths );

    BOOST_CHECK_EQUAL( route.netLength, pcbIUScale.mmToIU( 27 ) );
    BOOST_CHECK_EQUAL( route.segmentLength, pcbIUScale.mmToIU( 4 ) );
}


BOOST_AUTO_TEST_CASE( TheWidthSourceIsTheCustomSizeThenTheNetClassThenTheList )
{
    BOOST_CHECK( HeadsUpWidthSource( true, true ) == HEADS_UP_WIDTH_SOURCE::CUSTOM );
    BOOST_CHECK( HeadsUpWidthSource( true, false ) == HEADS_UP_WIDTH_SOURCE::CUSTOM );
    BOOST_CHECK( HeadsUpWidthSource( false, true ) == HEADS_UP_WIDTH_SOURCE::NET_CLASS );
    BOOST_CHECK( HeadsUpWidthSource( false, false ) == HEADS_UP_WIDTH_SOURCE::USER );
}


BOOST_AUTO_TEST_CASE( TheDeltaIsZeroRightAfterALocalOriginReset )
{
    PCB_SCREEN screen( VECTOR2I( pcbIUScale.mmToIU( 297 ), pcbIUScale.mmToIU( 210 ) ) );
    screen.m_LocalOrigin = VECTOR2D( 0, 0 );

    const VECTOR2D cursor( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 20 ) );

    BOOST_CHECK( HeadsUpDelta( cursor, screen ) == cursor );

    // What common.Control.resetLocalCoords does: the local origin becomes the cursor
    screen.m_LocalOrigin = cursor;

    BOOST_CHECK( HeadsUpDelta( cursor, screen ) == VECTOR2D( 0, 0 ) );

    // ... and the delta counts from there as the cursor moves on
    const VECTOR2D moved = cursor + VECTOR2D( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( -4 ) );

    BOOST_CHECK( HeadsUpDelta( moved, screen ) == VECTOR2D( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( -4 ) ) );

    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );
    state.delta = HeadsUpDelta( moved, screen );

    BOOST_CHECK_EQUAL( BuildHeadsUpLines( state )[1].text, wxS( "dX 3.0000  dY -4.0000  dist 5.0000 mm" ) );
}


BOOST_AUTO_TEST_CASE( EqualStatesSayTheSameAndTheWindowCanSkipThem )
{
    HEADS_UP_STATE a = sampleState( EDA_UNITS::MM );
    HEADS_UP_STATE b = sampleState( EDA_UNITS::MM );

    BOOST_CHECK( a == b );

    b.cursor.x += 1;
    BOOST_CHECK( !( a == b ) );

    b = a;
    b.route = HEADS_UP_ROUTE();
    BOOST_CHECK( !( a == b ) );
}


namespace
{
/// A board with a pad of U3 on net GND, a track of the same net beside it and a zone of another net under both
struct VIEWED_BOARD
{
    VIEWED_BOARD()
    {
        board.SetCopperLayerCount( 2 );

        gnd = new NETINFO_ITEM( &board, wxS( "GND" ), 1 );
        board.Add( gnd );
        vcc = new NETINFO_ITEM( &board, wxS( "VCC" ), 2 );
        board.Add( vcc );

        footprint = new FOOTPRINT( &board );
        footprint->SetReference( wxS( "U3" ) );
        footprint->SetPosition( VECTOR2I( 0, 0 ) );

        pad = new PAD( footprint );
        pad->SetPosition( VECTOR2I( 0, 0 ) );
        pad->SetSize( F_Cu, VECTOR2I( pcbIUScale.mmToIU( 1.6 ), pcbIUScale.mmToIU( 1.6 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( gnd );
        footprint->Add( pad );
        board.Add( footprint );

        track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 10 ), 0 ) );
        track->SetWidth( pcbIUScale.mmToIU( 0.4 ) );
        track->SetLayer( F_Cu );
        track->SetNet( vcc );
        board.Add( track );

        view.Add( footprint );
        footprint->RunOnChildren(
                [this]( BOARD_ITEM* aChild )
                {
                    view.Add( aChild );
                },
                RECURSE_MODE::NO_RECURSE );
        view.Add( track );

        for( int layer : { F_Cu, B_Cu, F_Fab, F_CrtYd } )
            view.SetLayerVisible( layer, true );

        view.SetLayerVisible( LAYER_PADS, true );
        view.SetLayerVisible( LAYER_FOOTPRINTS_FR, true );
        view.SetLayerVisible( LAYER_TRACKS, true );
    }

    // The view outlives the board, whose items tell it when they go
    KIGFX::VIEW   view;
    BOARD         board;
    NETINFO_ITEM* gnd;
    NETINFO_ITEM* vcc;
    FOOTPRINT*    footprint;
    PAD*          pad;
    PCB_TRACK*    track;
};
} // namespace


BOOST_FIXTURE_TEST_CASE( ThePadUnderThePointGivesItsNetAndItsFootprintsReference, VIEWED_BOARD )
{
    const HEADS_UP_ITEM found = FindHeadsUpItem( view, VECTOR2I( 0, 0 ), pcbIUScale.mmToIU( 0.01 ), F_Cu );

    BOOST_CHECK_EQUAL( found.netName, wxS( "GND" ) );
    BOOST_CHECK_EQUAL( found.reference, wxS( "U3" ) );
}


BOOST_FIXTURE_TEST_CASE( ATrackGivesItsNetAndNoReference, VIEWED_BOARD )
{
    const HEADS_UP_ITEM found =
            FindHeadsUpItem( view, VECTOR2I( pcbIUScale.mmToIU( 7 ), 0 ), pcbIUScale.mmToIU( 0.01 ), F_Cu );

    BOOST_CHECK_EQUAL( found.netName, wxS( "VCC" ) );
    BOOST_CHECK( found.reference.IsEmpty() );
}


BOOST_FIXTURE_TEST_CASE( EmptyBoardUnderThePointGivesNothing, VIEWED_BOARD )
{
    const HEADS_UP_ITEM found =
            FindHeadsUpItem( view, VECTOR2I( pcbIUScale.mmToIU( 30 ), pcbIUScale.mmToIU( 30 ) ), 1000, F_Cu );

    BOOST_CHECK( found == HEADS_UP_ITEM() );
}


BOOST_FIXTURE_TEST_CASE( TheMarginIsHowFarOffAnItemTheCursorMayBe, VIEWED_BOARD )
{
    // The track is 0.4 mm wide, so a point 0.3 mm off its axis is 0.1 mm off its edge
    const VECTOR2I off( pcbIUScale.mmToIU( 7 ), pcbIUScale.mmToIU( 0.3 ) );

    BOOST_CHECK( FindHeadsUpItem( view, off, pcbIUScale.mmToIU( 0.01 ), F_Cu ).netName.IsEmpty() );
    BOOST_CHECK_EQUAL( FindHeadsUpItem( view, off, pcbIUScale.mmToIU( 0.15 ), F_Cu ).netName, wxS( "VCC" ) );
}


BOOST_FIXTURE_TEST_CASE( ALayerTheViewDoesNotDrawIsNotHit, VIEWED_BOARD )
{
    view.SetLayerVisible( F_Cu, false );
    view.SetLayerVisible( LAYER_TRACKS, false );

    BOOST_CHECK( FindHeadsUpItem( view, VECTOR2I( pcbIUScale.mmToIU( 7 ), 0 ), 1000, F_Cu ).netName.IsEmpty() );
}


BOOST_AUTO_TEST_CASE( TheDisplaySettingIsOnUntilItIsToggled )
{
    BOOST_CHECK( IsHeadsUpShown( HEADS_UP_DEFAULT ) );
    BOOST_CHECK( IsHeadsUpShown( HEADS_UP_ON ) );
    BOOST_CHECK( !IsHeadsUpShown( HEADS_UP_OFF ) );

    // A value that is none of the three is the default
    BOOST_CHECK_EQUAL( IsHeadsUpShown( 7 ), IsHeadsUpShown( HEADS_UP_DEFAULT ) );

    BOOST_CHECK_EQUAL( ToggledHeadsUpSetting( HEADS_UP_DEFAULT ), HEADS_UP_OFF );
    BOOST_CHECK_EQUAL( ToggledHeadsUpSetting( HEADS_UP_ON ), HEADS_UP_OFF );
    BOOST_CHECK_EQUAL( ToggledHeadsUpSetting( HEADS_UP_OFF ), HEADS_UP_ON );
}


BOOST_AUTO_TEST_CASE( TheDisplayAndFollowSettingsStartAtTheirDefaults )
{
    PCBNEW_SETTINGS settings;

    // An int that stores the default apart from an explicit choice, not a bool
    BOOST_CHECK_EQUAL( settings.m_HeadsUpMode, HEADS_UP_DEFAULT );
    BOOST_CHECK( !settings.m_IsHeadsUpFollowingCursor );

    // Both are stored under the viewer settings' aui section, the display as the int it is
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "aui.heads_up_display" ), -1 );
    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "aui.heads_up_follows_cursor" ), false );

    settings.m_HeadsUpMode = HEADS_UP_OFF;
    settings.m_IsHeadsUpFollowingCursor = true;
    settings.Store();

    BOOST_CHECK_EQUAL( settings.Internals()->Get<int>( "aui.heads_up_display" ), 0 );
    BOOST_CHECK_EQUAL( settings.Internals()->Get<bool>( "aui.heads_up_follows_cursor" ), true );
}


BOOST_AUTO_TEST_SUITE_END()


namespace
{
struct HEADS_UP_ACTION
{
    TOOL_ACTION* m_action;
    std::string  m_name;
    int          m_altiumKey;
};


std::vector<HEADS_UP_ACTION> headsUpActions()
{
    return { { &PCB_ACTIONS::toggleHeadsUp, "pcb.Control.toggleHeadsUp", MD_SHIFT + 'H' },
             { &PCB_ACTIONS::toggleHeadsUpFollow, "pcb.Control.toggleHeadsUpFollow", MD_SHIFT + 'G' },
             { &PCB_ACTIONS::resetHeadsUpDelta, "pcb.Control.resetHeadsUpDelta", WXK_INSERT } };
}


int boundKey( const std::string& aName, std::pair<int, int> aCompiledKeys, const std::string& aEditorScope,
              bool aIsContextAction = false )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    return ApplyHotKeyLayer( layer, aName, aCompiledKeys, aEditorScope, aIsContextAction ).first;
}
} // namespace


BOOST_AUTO_TEST_SUITE( HeadsUpKeys )


BOOST_AUTO_TEST_CASE( EveryHeadsUpActionIsRegisteredAndNamedAsTheTableNamesIt )
{
    const std::list<TOOL_ACTION*>& registered = ACTION_MANAGER::GetActionList();

    for( const HEADS_UP_ACTION& entry : headsUpActions() )
    {
        BOOST_CHECK_EQUAL( entry.m_action->GetName(), entry.m_name );
        BOOST_CHECK_MESSAGE( std::find( registered.begin(), registered.end(), entry.m_action ) != registered.end(),
                             entry.m_name << " is not registered" );
    }
}


BOOST_AUTO_TEST_CASE( TheHeadsUpActionsAreBoundToTheirKeys )
{
    for( const HEADS_UP_ACTION& entry : headsUpActions() )
    {
        const std::pair<int, int> compiled = { entry.m_action->GetHotKey(), entry.m_action->GetHotKeyAlt() };

        BOOST_CHECK_MESSAGE( boundKey( entry.m_name, compiled, "pcb." ) == entry.m_altiumKey,
                             entry.m_name << " is not on its key" );
        BOOST_CHECK_EQUAL( entry.m_action->GetHotKey(), 0 );
    }
}


BOOST_AUTO_TEST_CASE( ShiftGFollowsTheCursorInThePcbEditorsAndStillStepsTheGridInTheSchematicEditor )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    // The table holds Shift+G for the previous grid, which the schematic editor keeps, and for the display following
    // the cursor, a pcbnew. action ...
    BOOST_CHECK( layer.m_bindings.at( "common.Control.gridPrev" ).first == MD_SHIFT + 'G' );
    BOOST_CHECK( layer.m_bindings.at( "pcb.Control.toggleHeadsUpFollow" ).first == MD_SHIFT + 'G' );

    // ... and in the PCB editors the second wins, as the grid list's G does over the next grid: an action of the frame
    // whose key is not its compiled one is promoted ahead of a common. action on the same key
    BOOST_CHECK( PCB_ACTIONS::toggleHeadsUpFollow.GetName().starts_with( "pcb." ) );
    BOOST_CHECK_EQUAL( PCB_ACTIONS::toggleHeadsUpFollow.GetHotKey(), 0 );
    BOOST_CHECK( PCB_ACTIONS::toggleHeadsUpFollow.GetScope() == AS_GLOBAL );

    // Shift+H has no other owner anywhere in the table
    for( const auto& [name, keys] : layer.m_bindings )
    {
        if( name != "pcb.Control.toggleHeadsUp" )
            BOOST_CHECK_MESSAGE( keys.first != MD_SHIFT + 'H' && keys.second != MD_SHIFT + 'H',
                                 name << " also holds Shift+H" );
    }
}


BOOST_AUTO_TEST_CASE( InsertZeroesTheDeltaAndSpaceKeepsOnlyItsRoleInACommand )
{
    DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();

    // resetLocalCoords is compiled on Space, and the key table has taken Space in both editors
    BOOST_CHECK_EQUAL( ACTIONS::resetLocalCoords.GetHotKey(), ' ' );
    BOOST_CHECK_EQUAL( boundKey( "common.Control.resetLocalCoords", { ' ', 0 }, "pcb." ), 0 );
    BOOST_CHECK_EQUAL( boundKey( "common.Control.resetLocalCoords", { ' ', 0 }, "sch." ), 0 );

    // Space is still what the move and placement loops take, as context aliases
    BOOST_CHECK( layer.m_bindings.at( "pcb.InteractiveEdit.rotateCcwWhileMoving" ).first == ' ' );
    BOOST_CHECK( PCB_ACTIONS::rotateCcwWhileMoving.GetScope() == AS_CONTEXT );

    // The new action is bound to Insert, in the PCB editors alone: the schematic's Repeat Last Item keeps its key
    BOOST_CHECK_EQUAL( boundKey( "sch.InteractiveEdit.repeatDrawItem", { WXK_INSERT, 0 }, "sch." ), WXK_INSERT );

    // ... and Insert leaves the point editor's Create Corner in the PCB editors, which the table has no row for. Its
    // stock key is Insert except on macOS, where it is F1, which the profile leaves alone. Both cases are checked on
    // every platform, since the layer is given the compiled keys.
#ifdef __WXMAC__
    const int stockAddCornerKey = WXK_F1;
#else
    const int stockAddCornerKey = WXK_INSERT;
#endif
    BOOST_CHECK_EQUAL( PCB_ACTIONS::pointEditorAddCorner.GetHotKey(), stockAddCornerKey );
    BOOST_CHECK_EQUAL( boundKey( "pcb.PointEditor.addCorner", { WXK_INSERT, 0 }, "pcb." ), 0 );
    BOOST_CHECK_EQUAL( boundKey( "pcb.PointEditor.addCorner", { WXK_F1, 0 }, "pcb." ), WXK_F1 );
}


BOOST_AUTO_TEST_SUITE_END()


/**
 * The cost of the display on a board of the user's choosing, for the pull request that introduced it. It does nothing
 * unless RECKLESS_HEADS_UP_BOARD names a board file, so the suites never pay for it.
 */
BOOST_AUTO_TEST_SUITE( HeadsUpCost )


BOOST_AUTO_TEST_CASE( PlacingAPourNamesTheCornerModeAsAltiumDoes )
{
    BOOST_CHECK_EQUAL( HeadsUpCornerModeName( LEADER_MODE::DEG45 ), wxString( wxS( "Line 90/45" ) ) );
    BOOST_CHECK_EQUAL( HeadsUpCornerModeName( LEADER_MODE::DEG90 ), wxString( wxS( "Line 90" ) ) );
    BOOST_CHECK_EQUAL( HeadsUpCornerModeName( LEADER_MODE::DIRECT ), wxString( wxS( "Line Any Angle" ) ) );
    BOOST_CHECK_EQUAL( BuildHeadsUpPourPrompt( LEADER_MODE::DEG45 ),
                       wxString( wxS( "Placing Polygon Pour: Line 90/45" ) ) );
}


BOOST_AUTO_TEST_CASE( MeasureTheWorkOneCursorMoveCostsOnABoard )
{
    const char* path = std::getenv( "RECKLESS_HEADS_UP_BOARD" );

    if( !path )
        return;

    // The view outlives the board, whose items tell it when they go
    KIGFX::VIEW view;

    IO_RELEASER<PCB_IO>    plugin( PCB_IO_MGR::FindPlugin( PCB_IO_MGR::KICAD_SEXP ) );
    std::unique_ptr<BOARD> board = plugin->LoadBoard( wxString::FromUTF8( path ), nullptr );
    BOOST_REQUIRE( board );

    for( BOARD_ITEM* item : board->Tracks() )
        view.Add( item );

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        view.Add( footprint );
        footprint->RunOnChildren(
                [&]( BOARD_ITEM* aChild )
                {
                    view.Add( aChild );
                },
                RECURSE_MODE::NO_RECURSE );
    }

    for( ZONE* zone : board->Zones() )
        view.Add( zone );

    for( int layer = 0; layer < LAYER_ID_COUNT; layer++ )
        view.SetLayerVisible( layer, true );

    const BOX2I box = board->GetBoundingBox();
    const int   moves = 20000;

    HEADS_UP_STATE state = sampleState( EDA_UNITS::MM );
    size_t         hits = 0;

    auto start = std::chrono::steady_clock::now();

    for( int move = 0; move < moves; move++ )
    {
        const VECTOR2I position(
                box.GetX() + ( static_cast<long long>( move ) * 7919 ) % std::max<long long>( 1, box.GetWidth() ),
                box.GetY() + ( static_cast<long long>( move ) * 104729 ) % std::max<long long>( 1, box.GetHeight() ) );

        state.cursor = position;
        state.item = FindHeadsUpItem( view, position, pcbIUScale.mmToIU( 0.05 ), F_Cu );
        hits += !state.item.netName.IsEmpty();

        const std::vector<HEADS_UP_LINE> lines = BuildHeadsUpLines( state );
        hits += lines.size() == 0;
    }

    auto elapsed = std::chrono::steady_clock::now() - start;

    const double milliseconds = std::chrono::duration<double, std::milli>( elapsed ).count();

    std::ostringstream report;
    report << "board " << path << ": " << board->Tracks().size() << " tracks, " << board->Footprints().size()
           << " footprints; " << moves << " moves in " << milliseconds << " ms, " << milliseconds * 1000.0 / moves
           << " us per move (" << hits << " hits)";

    BOOST_TEST_MESSAGE( report.str() );
}


BOOST_AUTO_TEST_SUITE_END()

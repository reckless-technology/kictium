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
 * @file test_board_insight_hover.cpp
 * What Board Insight's hover box says (#223, Altium-style note, #pcb-views), without a window: the lines for a pad, a
 * track with a net, a footprint and an object with a violation, and the settings' defaults.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>

#include <base_units.h>
#include <board.h>
#include <footprint.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <pcbnew_settings.h>

#include <drc/drc_item.h>
#include <drc/drc_violation_index.h>
#include <drc/drc_violation_text.h>
#include <widgets/pcb_heads_up_model.h>


namespace
{
HEADS_UP_STATE cursorState()
{
    HEADS_UP_STATE state;

    state.units = EDA_UNITS::MM;
    state.cursor = VECTOR2D( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 20 ) );
    state.delta = VECTOR2D( pcbIUScale.mmToIU( 3 ), pcbIUScale.mmToIU( 4 ) );
    state.layerName = wxS( "F.Cu" );
    state.gridX = pcbIUScale.mmToIU( 0.5 );
    state.gridY = pcbIUScale.mmToIU( 0.5 );
    state.isSnapEnabled = true;

    return state;
}


/// R1 (10k, a 0603 resistor) with a pad on net SIG, and a track of the same net, in a net class of its own
struct HOVER_BOARD
{
    HOVER_BOARD()
    {
        board.SetCopperLayerCount( 2 );

        sig = new NETINFO_ITEM( &board, wxS( "SIG" ), 1 );
        board.Add( sig );

        std::shared_ptr<NETCLASS> fast = std::make_shared<NETCLASS>( wxS( "Fast" ) );
        sig->SetNetClass( fast );

        footprint = new FOOTPRINT( &board );
        footprint->SetReference( wxS( "R1" ) );
        footprint->SetValue( wxS( "10k" ) );
        footprint->SetFPID( LIB_ID( wxS( "Resistor_SMD" ), wxS( "R_0603" ) ) );

        pad = new PAD( footprint );
        pad->SetNumber( wxS( "1" ) );
        pad->SetNet( sig );
        footprint->Add( pad );
        board.Add( footprint );

        track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );
        track->SetLayer( F_Cu );
        track->SetNet( sig );
        board.Add( track );
    }

    BOARD         board;
    NETINFO_ITEM* sig;
    FOOTPRINT*    footprint;
    PAD*          pad;
    PCB_TRACK*    track;
};


HEADS_UP_ITEM itemOf( const BOARD_CONNECTED_ITEM* aItem, const wxString& aReference )
{
    HEADS_UP_ITEM item;

    item.netName = aItem->GetNetname();
    item.reference = aReference;

    return item;
}
} // namespace


BOOST_AUTO_TEST_SUITE( BoardInsightHover )


BOOST_AUTO_TEST_CASE( TheHoverBoxOpensWithTheHeadsUpLines )
{
    const std::vector<HEADS_UP_LINE> hover = BuildHoverLines( cursorState(), HOVER_DETAILS() );
    const std::vector<HEADS_UP_LINE> headsUp = BuildHeadsUpLines( cursorState() );

    BOOST_REQUIRE_GE( hover.size(), 4u );
    BOOST_REQUIRE_GE( headsUp.size(), 4u );

    for( size_t i = 0; i < 4; ++i )
        BOOST_CHECK( hover[i] == headsUp[i] );

    BOOST_CHECK_EQUAL( hover[0].text, wxS( "X 10.0000  Y 20.0000 mm" ) );
    BOOST_CHECK_EQUAL( hover[2].text, wxS( "Layer F.Cu" ) );
    BOOST_CHECK_EQUAL( hover[3].text, wxS( "Grid 0.5000 mm, snap on" ) );
}


BOOST_AUTO_TEST_CASE( OverNothingTheDetailLinesSayDashes )
{
    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( cursorState(), HOVER_DETAILS() );

    BOOST_REQUIRE_EQUAL( lines.size(), 6u );
    BOOST_CHECK_EQUAL( lines[4].text, wxS( "Net -  Class -" ) );
    BOOST_CHECK_EQUAL( lines[5].text, wxS( "Component -  Value -" ) );
}


BOOST_FIXTURE_TEST_CASE( APadSaysItsNetItsClassAndItsComponent, HOVER_BOARD )
{
    const HOVER_DETAILS details = HoverDetailsFor( board, itemOf( pad, wxS( "R1" ) ) );

    BOOST_CHECK_EQUAL( details.netName, wxS( "SIG" ) );
    BOOST_CHECK_EQUAL( details.netClass, wxS( "Fast" ) );
    BOOST_CHECK_EQUAL( details.reference, wxS( "R1" ) );
    BOOST_CHECK_EQUAL( details.value, wxS( "10k" ) );
    BOOST_CHECK_EQUAL( details.footprint, wxS( "R_0603" ) );

    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( cursorState(), details );

    BOOST_REQUIRE_EQUAL( lines.size(), 7u );
    BOOST_CHECK_EQUAL( lines[4].text, wxS( "Net SIG  Class Fast" ) );
    BOOST_CHECK_EQUAL( lines[5].text, wxS( "Component R1  Value 10k" ) );
    BOOST_CHECK_EQUAL( lines[6].text, wxS( "Footprint R_0603" ) );
}


BOOST_FIXTURE_TEST_CASE( ATrackSaysItsNetAndNoComponent, HOVER_BOARD )
{
    const HOVER_DETAILS details = HoverDetailsFor( board, itemOf( track, wxEmptyString ) );

    BOOST_CHECK_EQUAL( details.netName, wxS( "SIG" ) );
    BOOST_CHECK_EQUAL( details.netClass, wxS( "Fast" ) );
    BOOST_CHECK( details.reference.IsEmpty() );

    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( cursorState(), details );

    BOOST_REQUIRE_EQUAL( lines.size(), 6u );
    BOOST_CHECK_EQUAL( lines[4].text, wxS( "Net SIG  Class Fast" ) );
    BOOST_CHECK_EQUAL( lines[5].text, wxS( "Component -  Value -" ) );
}


BOOST_FIXTURE_TEST_CASE( ANetWithNoClassOfItsOwnIsInTheDefaultClass, HOVER_BOARD )
{
    sig->SetNetClass( nullptr );

    // The net is on the board but has no class assigned yet, which the box says as the default class
    const HOVER_DETAILS details = HoverDetailsFor( board, itemOf( track, wxEmptyString ) );

    BOOST_CHECK_EQUAL( details.netClass, wxString::FromUTF8( NETCLASS::Default ) );
}


BOOST_FIXTURE_TEST_CASE( AFootprintSaysItsComponentAndNoNet, HOVER_BOARD )
{
    HEADS_UP_ITEM item;
    item.reference = wxS( "R1" );

    const HOVER_DETAILS details = HoverDetailsFor( board, item );

    BOOST_CHECK( details.netName.IsEmpty() );
    BOOST_CHECK( details.netClass.IsEmpty() );
    BOOST_CHECK_EQUAL( details.value, wxS( "10k" ) );

    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( cursorState(), details );

    BOOST_REQUIRE_EQUAL( lines.size(), 7u );
    BOOST_CHECK_EQUAL( lines[4].text, wxS( "Net -  Class -" ) );
    BOOST_CHECK_EQUAL( lines[5].text, wxS( "Component R1  Value 10k" ) );
}


BOOST_FIXTURE_TEST_CASE( AViolationIsListedAboveTheNetAndComponentLines, HOVER_BOARD )
{
    PCB_TRACK* other = new PCB_TRACK( &board );
    other->SetStart( VECTOR2I( 0, pcbIUScale.mmToIU( 0.1 ) ) );
    other->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 5 ), pcbIUScale.mmToIU( 0.1 ) ) );
    other->SetLayer( F_Cu );
    board.Add( other );

    std::shared_ptr<DRC_ITEM> violation = DRC_ITEM::Create( DRCE_CLEARANCE );
    violation->SetItems( track, other );
    violation->SetMeasurement( DRC_MEASUREMENT( pcbIUScale.mmToIU( 0.2 ), pcbIUScale.mmToIU( 0.1 ) ) );
    board.Add( new PCB_MARKER( violation, VECTOR2I() ) );

    const DRC_VIOLATION_INDEX index( &board );

    HEADS_UP_STATE state = cursorState();
    state.item = itemOf( track, wxEmptyString );
    state.item.violationIds = DRC_VIOLATION_INDEX::IdsFor( track );
    state.violationLines = HeadsUpViolationLines( index, board, state.item, state.units );

    BOOST_REQUIRE( state.violationLines.has_value() );

    const std::vector<HEADS_UP_LINE> lines = BuildHoverLines( state, HoverDetailsFor( board, state.item ) );

    BOOST_REQUIRE_EQUAL( lines.size(), 4u + state.violationLines->size() + 2u );
    BOOST_CHECK( lines[4].text.StartsWith( wxS( "Clearance Constraint" ) ) );
    BOOST_CHECK_EQUAL( lines[lines.size() - 2].text, wxS( "Net SIG  Class Fast" ) );
}


BOOST_AUTO_TEST_CASE( TheSettingsDefaultToOnHalfASecondAndThreeQuartersOpaque )
{
    PCBNEW_SETTINGS settings;

    BOOST_CHECK( settings.m_IsHoverOn );
    BOOST_CHECK_EQUAL( settings.m_HoverDelayMilliseconds, HOVER_DEFAULT_DELAY_MS );
    BOOST_CHECK_EQUAL( settings.m_HoverOpacityPercent, HOVER_DEFAULT_OPACITY_PERCENT );
    BOOST_CHECK_EQUAL( HOVER_DEFAULT_DELAY_MS, 500 );
    BOOST_CHECK_EQUAL( HOVER_DEFAULT_OPACITY_PERCENT, 75 );
}


BOOST_AUTO_TEST_CASE( NoBoxOpensBeforeTheFirstMotionOverTheCanvas )
{
    const wxRect canvas( 0, 0, 800, 600 );

    BOOST_CHECK( !MayShowHover( std::nullopt, wxPoint( 100, 100 ), canvas ) );
    BOOST_CHECK( !MayShowHover( std::nullopt, wxPoint( 0, 0 ), canvas ) );
}


BOOST_AUTO_TEST_CASE( ABoxOpensWhereThePointerRestedAfterMotion )
{
    const wxRect  canvas( 0, 0, 800, 600 );
    const wxPoint rest( 100, 100 );

    BOOST_CHECK( MayShowHover( rest, rest, canvas ) );

    // The pointer moved on without the canvas seeing it, or left the canvas
    BOOST_CHECK( !MayShowHover( rest, wxPoint( 101, 100 ), canvas ) );
    BOOST_CHECK( !MayShowHover( wxPoint( 900, 100 ), wxPoint( 900, 100 ), canvas ) );
}


BOOST_AUTO_TEST_SUITE_END()

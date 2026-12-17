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
#include <map>
#include <set>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <lib_symbol.h>
#include <sch_pin.h>
#include <symbol_editor/symbol_wizard_model.h>

BOOST_TEST_DONT_PRINT_LOG_VALUE( SYMBOL_WIZARD_SIDE )

// The model of Altium's Symbol Wizard (#303): the pin list, the layouts, Smart Paste and the symbol it builds.

namespace
{
std::vector<SYMBOL_WIZARD_SIDE> sidesOf( const std::vector<SYMBOL_WIZARD_PIN>& aPins )
{
    std::vector<SYMBOL_WIZARD_SIDE> sides;

    for( const SYMBOL_WIZARD_PIN& pin : aPins )
        sides.push_back( pin.m_side );

    return sides;
}

/// Each built pin's number and where it connects, in mils
std::map<wxString, VECTOR2I> pinPlaces( LIB_SYMBOL& aSymbol )
{
    std::map<wxString, VECTOR2I> places;

    for( SCH_PIN* pin : aSymbol.GetGraphicalPins( 0, 0 ) )
    {
        VECTOR2I position = pin->GetPosition();
        places[pin->GetNumber()] = VECTOR2I( schIUScale.IUToMils( position.x ), schIUScale.IUToMils( position.y ) );
    }

    return places;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SymbolWizardModel )


BOOST_AUTO_TEST_CASE( FourPinsStartAsAltiumsDefaults )
{
    std::vector<SYMBOL_WIZARD_PIN> pins;
    SetSymbolWizardPinCount( pins, 4, SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE );

    BOOST_REQUIRE_EQUAL( pins.size(), 4u );

    for( size_t ii = 0; ii < pins.size(); ++ii )
    {
        BOOST_CHECK_EQUAL( pins[ii].m_designator, wxString::Format( wxS( "%zu" ), ii + 1 ) );
        BOOST_CHECK( pins[ii].m_type == ELECTRICAL_PINTYPE::PT_INPUT );
    }

    std::vector<SYMBOL_WIZARD_SIDE> expected = { SYMBOL_WIZARD_SIDE::LEFT, SYMBOL_WIZARD_SIDE::LEFT,
                                                 SYMBOL_WIZARD_SIDE::RIGHT, SYMBOL_WIZARD_SIDE::RIGHT };
    std::vector<SYMBOL_WIZARD_SIDE> sides = sidesOf( pins );
    BOOST_CHECK_EQUAL_COLLECTIONS( sides.begin(), sides.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( EachLayoutPutsThePinsOnItsSides )
{
    std::vector<SYMBOL_WIZARD_PIN> pins;
    SetSymbolWizardPinCount( pins, 6, SYMBOL_WIZARD_LAYOUT::QUAD_SIDE );

    // Six pins round four sides: the first two sides take the remainder
    std::vector<SYMBOL_WIZARD_SIDE> quad = { SYMBOL_WIZARD_SIDE::LEFT,   SYMBOL_WIZARD_SIDE::LEFT,
                                             SYMBOL_WIZARD_SIDE::BOTTOM, SYMBOL_WIZARD_SIDE::BOTTOM,
                                             SYMBOL_WIZARD_SIDE::RIGHT,  SYMBOL_WIZARD_SIDE::TOP };
    std::vector<SYMBOL_WIZARD_SIDE> sides = sidesOf( pins );
    BOOST_CHECK_EQUAL_COLLECTIONS( sides.begin(), sides.end(), quad.begin(), quad.end() );

    ApplySymbolWizardLayout( pins, SYMBOL_WIZARD_LAYOUT::CONNECTOR_ZIG_ZAG );
    BOOST_CHECK( pins[0].m_side == SYMBOL_WIZARD_SIDE::LEFT && pins[1].m_side == SYMBOL_WIZARD_SIDE::RIGHT );

    ApplySymbolWizardLayout( pins, SYMBOL_WIZARD_LAYOUT::SINGLE_IN_LINE );
    BOOST_CHECK( pins[5].m_side == SYMBOL_WIZARD_SIDE::BOTTOM );

    // Manual keeps the sides the rows give
    pins[2].m_side = SYMBOL_WIZARD_SIDE::TOP;
    ApplySymbolWizardLayout( pins, SYMBOL_WIZARD_LAYOUT::MANUAL );
    BOOST_CHECK( pins[2].m_side == SYMBOL_WIZARD_SIDE::TOP );
}


BOOST_AUTO_TEST_CASE( GrowingTheListNumbersOnAndShrinkingDropsTheLast )
{
    std::vector<SYMBOL_WIZARD_PIN> pins;
    SetSymbolWizardPinCount( pins, 2, SYMBOL_WIZARD_LAYOUT::MANUAL );
    pins[1].m_designator = wxS( "10" );

    SetSymbolWizardPinCount( pins, 4, SYMBOL_WIZARD_LAYOUT::MANUAL );
    BOOST_CHECK_EQUAL( pins[2].m_designator, wxString( wxS( "11" ) ) );
    BOOST_CHECK_EQUAL( pins[3].m_designator, wxString( wxS( "12" ) ) );

    SetSymbolWizardPinCount( pins, 1, SYMBOL_WIZARD_LAYOUT::MANUAL );
    BOOST_REQUIRE_EQUAL( pins.size(), 1u );
    BOOST_CHECK_EQUAL( pins[0].m_designator, wxString( wxS( "1" ) ) );
}


BOOST_AUTO_TEST_CASE( SmartPasteReadsColumnsByTheirNamesOrTheGridsOrder )
{
    std::vector<SYMBOL_WIZARD_PIN> pins;
    bool                           isSideGiven = false;

    // Named columns, in any order, with Altium's type names
    int pasted = SmartPasteSymbolWizardPins(
            pins,
            wxS( "Designator\tDisplay Name\tElectrical Type\tSide\r\n1\tVCC\tPower\tTop\r\n2\tGND\tPower\tBottom\r\n"
                 "3\tSDA\tIO\tLeft\n" ),
            isSideGiven );

    BOOST_REQUIRE_EQUAL( pasted, 3 );
    BOOST_CHECK( isSideGiven );
    BOOST_CHECK_EQUAL( pins[0].m_displayName, wxString( wxS( "VCC" ) ) );
    BOOST_CHECK( pins[0].m_type == ELECTRICAL_PINTYPE::PT_POWER_IN );
    BOOST_CHECK( pins[0].m_side == SYMBOL_WIZARD_SIDE::TOP );
    BOOST_CHECK( pins[2].m_type == ELECTRICAL_PINTYPE::PT_BIDI );

    // No names: the grid's columns after Position, Group first
    pasted = SmartPasteSymbolWizardPins( pins, wxS( "Port\tRESET\tA1\tInput\n" ), isSideGiven );
    BOOST_REQUIRE_EQUAL( pasted, 1 );
    BOOST_CHECK( !isSideGiven );
    BOOST_CHECK_EQUAL( pins[0].m_group, wxString( wxS( "Port" ) ) );
    BOOST_CHECK_EQUAL( pins[0].m_designator, wxString( wxS( "A1" ) ) );

    // Nothing to paste changes nothing
    BOOST_CHECK_EQUAL( SmartPasteSymbolWizardPins( pins, wxS( "\n\n" ), isSideGiven ), 0 );
    BOOST_CHECK_EQUAL( pins.size(), 1u );
}


BOOST_AUTO_TEST_CASE( TheBuiltSymbolGoesRoundItsBodyOnTheGrid )
{
    std::vector<SYMBOL_WIZARD_PIN> pins;
    SetSymbolWizardPinCount( pins, 4, SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE );

    std::unique_ptr<LIB_SYMBOL> symbol =
            BuildSymbolWizardSymbol( wxS( "Component_1" ), pins, SYMBOL_WIZARD_LAYOUT::DUAL_IN_LINE );
    std::map<wxString, VECTOR2I> places = pinPlaces( *symbol );

    BOOST_REQUIRE_EQUAL( places.size(), 4u );

    // 1 and 2 down the left, 3 and 4 up the right, every end on the 100 mil grid
    BOOST_CHECK( places[wxS( "1" )].x < 0 && places[wxS( "3" )].x > 0 );
    BOOST_CHECK( places[wxS( "1" )].y < places[wxS( "2" )].y );
    BOOST_CHECK( places[wxS( "3" )].y > places[wxS( "4" )].y );
    BOOST_CHECK_EQUAL( places[wxS( "2" )].y, places[wxS( "3" )].y );

    for( const auto& [number, place] : places )
        BOOST_CHECK( place.x % 100 == 0 && place.y % 100 == 0 );

    BOOST_CHECK_EQUAL( symbol->GetReferenceField().GetText(), wxString( wxS( "U" ) ) );
}


BOOST_AUTO_TEST_CASE( ANewSymbolIsTheFirstFreeComponentName )
{
    std::set<wxString> names = { wxS( "Component_1" ), wxS( "Component_2" ), wxS( "Component_4" ) };

    BOOST_CHECK_EQUAL( SymbolWizardNewSymbolName(
                               [&]( const wxString& aName )
                               {
                                   return names.count( aName ) > 0;
                               } ),
                       wxString( wxS( "Component_3" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

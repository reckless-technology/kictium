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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_symbol.h>
#include <sch_pin.h>
#include <sch_shape.h>

// LIB_SYMBOL::RemoveUnit, the model of Altium's Remove Part in the symbol editor (#303): the unit goes with what is
// drawn in it, and the units after it move down one with their names.

namespace
{
/// A symbol of four units, a pin in each numbered after its unit, a rectangle common to all, and units 2 to 4 named
struct FOUR_UNIT_SYMBOL
{
    FOUR_UNIT_SYMBOL() :
            m_symbol( wxS( "QUAD" ) )
    {
        m_symbol.SetUnitCount( 4, false );

        for( int unit = 1; unit <= 4; ++unit )
        {
            SCH_PIN* pin = new SCH_PIN( &m_symbol );

            pin->SetNumber( wxString::Format( wxS( "%d" ), unit ) );
            pin->SetUnit( unit );
            m_symbol.AddDrawItem( pin );
        }

        SCH_SHAPE* body = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );

        body->SetUnit( 0 );
        m_symbol.AddDrawItem( body );

        m_symbol.GetUnitDisplayNames() = { { 2, wxS( "B" ) }, { 3, wxS( "C" ) }, { 4, wxS( "D" ) } };
    }

    /// Each pin's number and the unit it is in
    std::map<wxString, int> pinUnits() const
    {
        std::map<wxString, int> units;

        for( const SCH_PIN* pin : m_symbol.GetGraphicalPins( 0, 0 ) )
            units[pin->GetNumber()] = pin->GetUnit();

        return units;
    }

    int commonShapes() const
    {
        int count = 0;

        for( const SCH_ITEM& item : m_symbol.GetDrawItems() )
            count += item.Type() == SCH_SHAPE_T && item.GetUnit() == 0 ? 1 : 0;

        return count;
    }

    LIB_SYMBOL m_symbol;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( LibSymbolRemoveUnit, FOUR_UNIT_SYMBOL )


BOOST_AUTO_TEST_CASE( RemovingAMiddleUnitMovesTheLaterUnitsDownWithTheirNames )
{
    BOOST_REQUIRE( m_symbol.RemoveUnit( 2 ) );

    BOOST_CHECK_EQUAL( m_symbol.GetUnitCount(), 3 );

    const std::map<wxString, int> expected = { { wxS( "1" ), 1 }, { wxS( "3" ), 2 }, { wxS( "4" ), 3 } };
    BOOST_CHECK( pinUnits() == expected );

    const std::map<int, wxString> names = { { 2, wxS( "C" ) }, { 3, wxS( "D" ) } };
    BOOST_CHECK( m_symbol.GetUnitDisplayNames() == names );

    BOOST_CHECK_EQUAL( commonShapes(), 1 );
}


BOOST_AUTO_TEST_CASE( RemovingTheLastUnitLeavesTheOthersAsTheyWere )
{
    BOOST_REQUIRE( m_symbol.RemoveUnit( 4 ) );

    BOOST_CHECK_EQUAL( m_symbol.GetUnitCount(), 3 );

    const std::map<wxString, int> expected = { { wxS( "1" ), 1 }, { wxS( "2" ), 2 }, { wxS( "3" ), 3 } };
    BOOST_CHECK( pinUnits() == expected );

    const std::map<int, wxString> names = { { 2, wxS( "B" ) }, { 3, wxS( "C" ) } };
    BOOST_CHECK( m_symbol.GetUnitDisplayNames() == names );
}


BOOST_AUTO_TEST_CASE( RemovingTheFirstUnitKeepsTheItemsCommonToAllUnits )
{
    BOOST_REQUIRE( m_symbol.RemoveUnit( 1 ) );

    const std::map<wxString, int> expected = { { wxS( "2" ), 1 }, { wxS( "3" ), 2 }, { wxS( "4" ), 3 } };
    BOOST_CHECK( pinUnits() == expected );
    BOOST_CHECK_EQUAL( commonShapes(), 1 );
}


BOOST_AUTO_TEST_CASE( AUnitThatIsNotThereOrTheOnlyOneIsNotRemoved )
{
    BOOST_CHECK( !m_symbol.RemoveUnit( 0 ) );
    BOOST_CHECK( !m_symbol.RemoveUnit( 5 ) );
    BOOST_CHECK_EQUAL( m_symbol.GetUnitCount(), 4 );

    for( int unit = 4; unit > 1; --unit )
        BOOST_REQUIRE( m_symbol.RemoveUnit( unit ) );

    BOOST_CHECK( !m_symbol.RemoveUnit( 1 ) );
    BOOST_CHECK_EQUAL( m_symbol.GetUnitCount(), 1 );
    BOOST_CHECK_EQUAL( pinUnits().size(), 1u );
}


BOOST_AUTO_TEST_CASE( ANewEmptyUnitIsAddedAfterTheLast )
{
    // Altium's New Part: SetUnitCount without copying, so the new unit holds nothing of its own
    m_symbol.SetUnitCount( 5, false );

    BOOST_CHECK_EQUAL( m_symbol.GetUnitCount(), 5 );
    BOOST_CHECK( m_symbol.GetGraphicalPins( 5, 0 ).empty() );
    BOOST_CHECK_EQUAL( pinUnits().size(), 4u );
}

BOOST_AUTO_TEST_SUITE_END()

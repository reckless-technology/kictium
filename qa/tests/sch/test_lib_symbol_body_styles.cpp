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
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_symbol.h>
#include <sch_pin.h>
#include <sch_shape.h>

// LIB_SYMBOL::AddBodyStyle, RemoveBodyStyle and RenameBodyStyle, the model of Altium's Tools > Mode ▸ in the symbol
// editor (#303): Altium's modes are KiCad's body styles.

namespace
{
/// A symbol with one body style: pin 1 in the standard body style, and a rectangle common to every body style
struct ONE_MODE_SYMBOL
{
    ONE_MODE_SYMBOL() :
            m_symbol( wxS( "GATE" ) )
    {
        SCH_PIN* pin = new SCH_PIN( &m_symbol );
        pin->SetNumber( wxS( "1" ) );
        pin->SetBodyStyle( 1 );
        m_symbol.AddDrawItem( pin );

        SCH_SHAPE* body = new SCH_SHAPE( SHAPE_T::RECTANGLE, LAYER_DEVICE );
        body->SetBodyStyle( 0 );
        m_symbol.AddDrawItem( body );
    }

    /// How many pins each body style has
    std::map<int, int> pinsByBodyStyle() const
    {
        std::map<int, int> pins;

        for( const SCH_PIN* pin : m_symbol.GetGraphicalPins( 0, 0 ) )
            pins[pin->GetBodyStyle()]++;

        return pins;
    }

    std::vector<wxString> names() const
    {
        std::vector<wxString> found;

        for( int bodyStyle = 1; bodyStyle <= m_symbol.GetBodyStyleCount(); ++bodyStyle )
            found.push_back( m_symbol.GetBodyStyleDescription( bodyStyle, false ) );

        return found;
    }

    LIB_SYMBOL m_symbol;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( LibSymbolBodyStyles, ONE_MODE_SYMBOL )


BOOST_AUTO_TEST_CASE( AddingAModeNamesTheFirstAndCopiesItsPins )
{
    BOOST_CHECK( !m_symbol.IsMultiBodyStyle() );
    BOOST_CHECK_EQUAL( m_symbol.AddBodyStyle( wxS( "Mode 1" ), wxS( "Normal" ) ), 2 );
    BOOST_CHECK_EQUAL( m_symbol.AddBodyStyle( wxS( "Mode 2" ), wxS( "Normal" ) ), 3 );

    std::vector<wxString> expected = { wxS( "Normal" ), wxS( "Mode 1" ), wxS( "Mode 2" ) };
    std::vector<wxString> found = names();
    BOOST_CHECK_EQUAL_COLLECTIONS( found.begin(), found.end(), expected.begin(), expected.end() );

    // Each mode has the standard body style's pin; the common rectangle stays common
    std::map<int, int> pins = pinsByBodyStyle();
    BOOST_CHECK_EQUAL( pins[1], 1 );
    BOOST_CHECK_EQUAL( pins[2], 1 );
    BOOST_CHECK_EQUAL( pins[3], 1 );

    int commonShapes = 0;

    for( const SCH_ITEM& item : m_symbol.GetDrawItems() )
        commonShapes += item.Type() == SCH_SHAPE_T && item.GetBodyStyle() == 0 ? 1 : 0;

    BOOST_CHECK_EQUAL( commonShapes, 1 );
}


BOOST_AUTO_TEST_CASE( RemovingAModeMovesTheLaterOnesDown )
{
    m_symbol.AddBodyStyle( wxS( "Mode 1" ), wxS( "Normal" ) );
    m_symbol.AddBodyStyle( wxS( "Mode 2" ), wxS( "Normal" ) );

    BOOST_CHECK( !m_symbol.RemoveBodyStyle( 1 ) ); // Normal stays
    BOOST_CHECK( !m_symbol.RemoveBodyStyle( 4 ) ); // not a mode of the symbol
    BOOST_REQUIRE( m_symbol.RemoveBodyStyle( 2 ) );

    std::vector<wxString> expected = { wxS( "Normal" ), wxS( "Mode 2" ) };
    std::vector<wxString> found = names();
    BOOST_CHECK_EQUAL_COLLECTIONS( found.begin(), found.end(), expected.begin(), expected.end() );

    std::map<int, int> pins = pinsByBodyStyle();
    BOOST_CHECK_EQUAL( pins.size(), 2u );
    BOOST_CHECK_EQUAL( pins[2], 1 );

    // The last added mode gone too: one body style, and no names
    BOOST_REQUIRE( m_symbol.RemoveBodyStyle( 2 ) );
    BOOST_CHECK( !m_symbol.IsMultiBodyStyle() );
    BOOST_CHECK( m_symbol.GetBodyStyleNames().empty() );
}


BOOST_AUTO_TEST_CASE( RenamingAModeKeepsTheOthers )
{
    BOOST_CHECK( !m_symbol.RenameBodyStyle( 1, wxS( "Single" ) ) ); // one mode: nothing to rename

    m_symbol.AddBodyStyle( wxS( "Mode 1" ), wxS( "Normal" ) );
    BOOST_CHECK( !m_symbol.RenameBodyStyle( 2, wxEmptyString ) );
    BOOST_REQUIRE( m_symbol.RenameBodyStyle( 2, wxS( "Open Collector" ) ) );

    std::vector<wxString> expected = { wxS( "Normal" ), wxS( "Open Collector" ) };
    std::vector<wxString> found = names();
    BOOST_CHECK_EQUAL_COLLECTIONS( found.begin(), found.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( DeMorgansStylesBecomeNamedModes )
{
    m_symbol.SetBodyStyleCount( 2, true, true );
    m_symbol.SetHasDeMorganBodyStyles( true );

    BOOST_CHECK_EQUAL( m_symbol.AddBodyStyle( wxS( "Mode 2" ), wxS( "Normal" ) ), 3 );
    BOOST_CHECK( !m_symbol.HasDeMorganBodyStyles() );

    std::vector<wxString> expected = { wxS( "Standard" ), wxS( "Alternate" ), wxS( "Mode 2" ) };
    std::vector<wxString> found = names();
    BOOST_CHECK_EQUAL_COLLECTIONS( found.begin(), found.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_SUITE_END()

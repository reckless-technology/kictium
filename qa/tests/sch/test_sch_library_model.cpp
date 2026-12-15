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
#include <memory>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_symbol.h>
#include <widgets/sch_library_model.h>

// What the symbol editor's SCH Library panel lists (#303, Altium-style note 5.21): a row per symbol with its Design
// Item ID and description, in the library tree's order.

namespace
{
std::unique_ptr<LIB_SYMBOL> symbolNamed( const wxString& aName, const wxString& aDescription )
{
    auto symbol = std::make_unique<LIB_SYMBOL>( aName );

    symbol->SetDescription( aDescription );
    return symbol;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchLibraryModel )


BOOST_AUTO_TEST_CASE( ARowIsTheSymbolsNameAndItsDescriptionOnOneLine )
{
    std::unique_ptr<LIB_SYMBOL> symbol = symbolNamed( wxS( "74LS125" ), wxS( "Quad buffer,\nthree-state\r\noutputs" ) );
    SCH_LIBRARY_SYMBOL_ROW      row = SchLibrarySymbolRow( *symbol );

    BOOST_CHECK_EQUAL( row.m_designItemId, wxString( wxS( "74LS125" ) ) );
    BOOST_CHECK_EQUAL( row.m_description, wxString( wxS( "Quad buffer, three-state outputs" ) ) );
}


BOOST_AUTO_TEST_CASE( RowsAreInTheLibraryTreesOrderWithNumbersComparedAsNumbersAndCaseIgnored )
{
    std::vector<std::unique_ptr<LIB_SYMBOL>> owned;

    for( const wxChar* name : { wxS( "R10" ), wxS( "c" ), wxS( "R2" ), wxS( "LED" ), wxS( "C1" ) } )
        owned.push_back( symbolNamed( name, wxEmptyString ) );

    std::vector<const LIB_SYMBOL*> symbols;

    for( const std::unique_ptr<LIB_SYMBOL>& symbol : owned )
        symbols.push_back( symbol.get() );

    symbols.push_back( nullptr ); // a symbol the library could not give is left out

    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows = SchLibrarySymbolRows( symbols );
    std::vector<wxString>               names;

    for( const SCH_LIBRARY_SYMBOL_ROW& row : rows )
        names.push_back( row.m_designItemId );

    std::vector<wxString> expected = { wxS( "c" ), wxS( "C1" ), wxS( "LED" ), wxS( "R2" ), wxS( "R10" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( names.begin(), names.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( AnEmptyLibraryHasNoRows )
{
    BOOST_CHECK( SchLibrarySymbolRows( {} ).empty() );
}


BOOST_AUTO_TEST_CASE( TheColumnsAreAltiums )
{
    std::vector<wxString> columns = SchLibrarySymbolColumns();
    std::vector<wxString> expected = { wxS( "Design Item ID" ), wxS( "Description" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( columns.begin(), columns.end(), expected.begin(), expected.end() );
}

BOOST_AUTO_TEST_SUITE_END()

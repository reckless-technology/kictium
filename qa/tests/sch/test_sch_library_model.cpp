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
#include <utility>
#include <vector>

#include <wx/filename.h>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_symbol.h>
#include <widgets/sch_library_model.h>

// What the symbol editor's SCH Library panel lists (#303, Altium-style note, #symbol-editor): a row per symbol with its
// Design Item ID and description, in the library tree's order.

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


namespace
{
std::vector<SCH_LIBRARY_SYMBOL_ROW> rowsNamed( const std::vector<std::pair<wxString, wxString>>& aNamesAndDescriptions )
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows;

    for( const auto& [name, description] : aNamesAndDescriptions )
        rows.push_back( SCH_LIBRARY_SYMBOL_ROW{ name, description } );

    return rows;
}


std::vector<wxString> namesOf( const std::vector<SCH_LIBRARY_SYMBOL_ROW>& aRows )
{
    std::vector<wxString> names;

    for( const SCH_LIBRARY_SYMBOL_ROW& row : aRows )
        names.push_back( row.m_designItemId );

    return names;
}
} // namespace


BOOST_AUTO_TEST_CASE( AColumnSortsEitherWayWithNumbersAsNumbers )
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows = rowsNamed( { { wxS( "R10" ), wxS( "resistor" ) },
                                                            { wxS( "c" ), wxS( "Capacitor" ) },
                                                            { wxS( "R2" ), wxS( "resistor" ) },
                                                            { wxS( "LED" ), wxS( "diode 2" ) } } );

    SortSchLibraryRows( rows, SCH_LIBRARY_COLUMN::DESIGN_ITEM_ID, false );
    std::vector<wxString> descending = namesOf( rows );
    std::vector<wxString> expectedDescending = { wxS( "R10" ), wxS( "R2" ), wxS( "LED" ), wxS( "c" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( descending.begin(), descending.end(), expectedDescending.begin(),
                                   expectedDescending.end() );

    // Description, the two resistors in Design Item ID order between themselves
    SortSchLibraryRows( rows, SCH_LIBRARY_COLUMN::DESCRIPTION, true );
    std::vector<wxString> byDescription = namesOf( rows );
    std::vector<wxString> expectedByDescription = { wxS( "c" ), wxS( "LED" ), wxS( "R2" ), wxS( "R10" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( byDescription.begin(), byDescription.end(), expectedByDescription.begin(),
                                   expectedByDescription.end() );
}


BOOST_AUTO_TEST_CASE( TheMaskMatchesNamesByWildcardOrByText )
{
    SCH_LIBRARY_SYMBOL_ROW opAmp{ wxS( "LM358" ), wxS( "Dual op amp" ) };

    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxEmptyString ) );
    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxS( "*" ) ) );
    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxS( "lm3*" ) ) );
    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxS( "LM35?" ) ) );
    BOOST_CHECK( !SchLibraryRowMatchesMask( opAmp, wxS( "35*" ) ) ); // a pattern is for the whole name
    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxS( "358" ) ) );  // plain text anywhere in it
    BOOST_CHECK( SchLibraryRowMatchesMask( opAmp, wxS( " m3 " ) ) );
    BOOST_CHECK( !SchLibraryRowMatchesMask( opAmp, wxS( "amp" ) ) ); // the name only, not the description
}


BOOST_AUTO_TEST_CASE( AMaskKeepsTheMatchingRowsInTheirOrder )
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows = rowsNamed( { { wxS( "BC307" ), wxEmptyString },
                                                            { wxS( "74LS125" ), wxEmptyString },
                                                            { wxS( "BC237" ), wxEmptyString } } );

    std::vector<wxString> masked = namesOf( FilterSchLibraryRows( rows, wxS( "bc*" ) ) );
    std::vector<wxString> expected = { wxS( "BC307" ), wxS( "BC237" ) };
    BOOST_CHECK_EQUAL_COLLECTIONS( masked.begin(), masked.end(), expected.begin(), expected.end() );
    BOOST_CHECK_EQUAL( FilterSchLibraryRows( rows, wxS( "*" ) ).size(), rows.size() );
}


BOOST_AUTO_TEST_CASE( DeleteAsksInAltiumsWords )
{
    BOOST_CHECK_EQUAL( SchLibraryDeletePrompt( wxS( "Component_1" ), wxS( "Schlib1" ) ),
                       wxString( wxS( "Delete component [Component_1] from library Schlib1?" ) ) );
}


BOOST_AUTO_TEST_CASE( PlaceOpensTheProjectsRootSheetOrANewSchematic )
{
    wxFileName project( wxFileName::GetTempDir(), wxS( "maker.kicad_pro" ) );
    wxFileName root( wxFileName::GetTempDir(), wxS( "maker.kicad_sch" ) );

    BOOST_CHECK_EQUAL( SchLibraryPlaceSchematic( project.GetFullPath(), false ), root.GetFullPath() );
    BOOST_CHECK( SchLibraryPlaceSchematic( project.GetFullPath(), true ).IsEmpty() );
    BOOST_CHECK( SchLibraryPlaceSchematic( wxEmptyString, false ).IsEmpty() );
}

BOOST_AUTO_TEST_SUITE_END()

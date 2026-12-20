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
#include <algorithm>
#include <memory>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <lib_symbol.h>
#include <sch_field.h>
#include <widgets/symbol_model_list.h>

// What the symbol editor's Editor pane lists (#303, Altium-style note, #symbol-editor): the models a symbol carries,
// its footprint and its simulation model, with Model, Type, Location and Description.

namespace
{
void addField( LIB_SYMBOL& aSymbol, const wxString& aName, const wxString& aText )
{
    SCH_FIELD* field = new SCH_FIELD( &aSymbol, FIELD_T::USER, aName );

    field->SetText( aText );
    aSymbol.AddField( field );
}
} // namespace


BOOST_AUTO_TEST_SUITE( SymbolModelList )


BOOST_AUTO_TEST_CASE( TheColumnsAreModelTypeLocationAndDescription )
{
    std::vector<wxString> expected = { wxS( "Model" ), wxS( "Type" ), wxS( "Location" ), wxS( "Description" ) };
    std::vector<wxString> columns = SymbolModelColumns();

    BOOST_CHECK_EQUAL_COLLECTIONS( columns.begin(), columns.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( ASymbolWithNoModelsHasNoRows )
{
    LIB_SYMBOL symbol( wxS( "74LS125" ) );

    // Footprint filters narrow the chooser; they are not a model
    wxArrayString filters;
    filters.Add( wxS( "DIP?14*" ) );
    symbol.SetFPFilters( filters );

    BOOST_CHECK( SymbolModelRows( symbol ).empty() );
}


BOOST_AUTO_TEST_CASE( TheFootprintIsListedByItsNameWithItsLibraryAsItsLocation )
{
    LIB_SYMBOL symbol( wxS( "74LS125" ) );
    symbol.GetFootprintField().SetText( wxS( "Package_DIP:DIP-14_W7.62mm" ) );

    std::vector<SYMBOL_MODEL_ROW> rows = SymbolModelRows( symbol );

    BOOST_REQUIRE_EQUAL( rows.size(), 1u );
    BOOST_CHECK( rows[0].m_kind == SYMBOL_MODEL_KIND::FOOTPRINT );
    BOOST_CHECK_EQUAL( rows[0].m_model, wxString( wxS( "DIP-14_W7.62mm" ) ) );
    BOOST_CHECK_EQUAL( rows[0].m_type, wxString( wxS( "Footprint" ) ) );
    BOOST_CHECK_EQUAL( rows[0].m_location, wxString( wxS( "Package_DIP" ) ) );
    BOOST_CHECK( rows[0].m_description.IsEmpty() );
}


BOOST_AUTO_TEST_CASE( AFootprintNamedWithoutItsLibraryIsListedByTheNameAlone )
{
    LIB_SYMBOL symbol( wxS( "R" ) );
    symbol.GetFootprintField().SetText( wxS( "  R_0603  " ) );

    std::vector<SYMBOL_MODEL_ROW> rows = SymbolModelRows( symbol );

    BOOST_REQUIRE_EQUAL( rows.size(), 1u );
    BOOST_CHECK_EQUAL( rows[0].m_model, wxString( wxS( "R_0603" ) ) );
    BOOST_CHECK( rows[0].m_location.IsEmpty() );
}


BOOST_AUTO_TEST_CASE( ASimulationModelFromALibraryComesAfterTheFootprint )
{
    LIB_SYMBOL symbol( wxS( "LM358" ) );
    symbol.GetFootprintField().SetText( wxS( "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm" ) );
    addField( symbol, wxS( "Sim.Library" ), wxS( "models/opamps.lib" ) );
    addField( symbol, wxS( "Sim.Name" ), wxS( "LM358" ) );
    addField( symbol, wxS( "Sim.Device" ), wxS( "SUBCKT" ) );

    std::vector<SYMBOL_MODEL_ROW> rows = SymbolModelRows( symbol );

    BOOST_REQUIRE_EQUAL( rows.size(), 2u );
    BOOST_CHECK( rows[0].m_kind == SYMBOL_MODEL_KIND::FOOTPRINT );
    BOOST_CHECK( rows[1].m_kind == SYMBOL_MODEL_KIND::SIMULATION );
    BOOST_CHECK_EQUAL( rows[1].m_model, wxString( wxS( "LM358" ) ) );
    BOOST_CHECK_EQUAL( rows[1].m_type, wxString( wxS( "Simulation" ) ) );
    BOOST_CHECK_EQUAL( rows[1].m_location, wxString( wxS( "models/opamps.lib" ) ) );
    BOOST_CHECK_EQUAL( rows[1].m_description, wxString( wxS( "SUBCKT" ) ) );
}


BOOST_AUTO_TEST_CASE( ABuiltInSimulationModelIsListedByItsDeviceAndType )
{
    LIB_SYMBOL symbol( wxS( "POT" ) );
    addField( symbol, wxS( "Sim.Device" ), wxS( "R" ) );
    addField( symbol, wxS( "Sim.Type" ), wxS( "POT" ) );

    std::vector<SYMBOL_MODEL_ROW> rows = SymbolModelRows( symbol );

    BOOST_REQUIRE_EQUAL( rows.size(), 1u );
    BOOST_CHECK( rows[0].m_kind == SYMBOL_MODEL_KIND::SIMULATION );
    BOOST_CHECK_EQUAL( rows[0].m_model, wxString( wxS( "R POT" ) ) );
    BOOST_CHECK_EQUAL( rows[0].m_location, wxString( wxS( "Built-in" ) ) );
    BOOST_CHECK_EQUAL( rows[0].m_description, wxString( wxS( "R POT" ) ) );
}


BOOST_AUTO_TEST_CASE( RemovingASimulationModelTakesEverySimFieldAndNothingElse )
{
    std::vector<wxString> names = SimulationModelFieldNames();

    for( const wxChar* name : { wxS( "Sim.Device" ), wxS( "Sim.Type" ), wxS( "Sim.Pins" ), wxS( "Sim.Params" ),
                                wxS( "Sim.Library" ), wxS( "Sim.Name" ) } )
    {
        BOOST_CHECK_MESSAGE( std::find( names.begin(), names.end(), wxString( name ) ) != names.end(), name );
    }

    for( const wxChar* name : { wxS( "Value" ), wxS( "Reference" ), wxS( "Footprint" ) } )
        BOOST_CHECK_MESSAGE( std::find( names.begin(), names.end(), wxString( name ) ) == names.end(), name );
}


BOOST_AUTO_TEST_SUITE_END()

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
 * The library paths, model names, parameters and IBIS fields of a simulation model do not depend on the computer's
 * character set (#1288): the simulator holds them in UTF-8 and opens the files they name.
 */

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <vector>

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filefn.h>

#include <lib_symbol.h>
#include <reporter.h>
#include <sch_field.h>
#include <sim/sim_lib_mgr.h>
#include <sim/sim_model.h>
#include <sim/sim_model_multiunit.h>
#include <sim/spice_generator.h>


namespace
{

// A letter which Latin-1 holds and one which it does not, as the names of a folder, a library and a model carry them
const wxString c_accented = wxString::FromUTF8( "\xC3\xA9" );
const wxString c_omega = wxString::FromUTF8( "\xCE\xA9" );

const std::vector<wxString> c_pins = { wxS( "1" ), wxS( "2" ) };


void writeFile( const wxString& aPath, const wxString& aText )
{
    wxFFile file( aPath, wxS( "wb" ) );

    BOOST_REQUIRE( file.IsOpened() );
    BOOST_REQUIRE( file.Write( aText, wxConvUTF8 ) );
}


/// A folder, a library in it and a model in that, each named beyond Latin-1
struct NAMED_LIBRARY
{
    NAMED_LIBRARY() :
            tempDir( wxS( "sim_text" ) ),
            folder( tempDir.PathStr() + wxS( "/" ) + c_accented + c_omega ),
            path( folder + wxS( "/" ) + c_omega + wxS( ".lib" ) ),
            model( wxS( "m" ) + c_accented + c_omega )
    {
        BOOST_REQUIRE( wxMkdir( folder ) );
        writeFile( path, wxS( ".model " ) + model + wxS( " R(r=1k)\n" ) );
    }

    KI_TEST::SCOPED_TEMP_DIR tempDir;
    wxString                 folder;
    wxString                 path;
    wxString                 model;
};


struct SYMBOL_FIELDS
{
    SYMBOL_FIELDS() :
            symbol( wxS( "symbol" ), nullptr )
    {
        symbol.GetReferenceField().SetText( wxS( "R1" ) );
        fields = { symbol.GetReferenceField() };
    }

    void Set( const wxString& aName, const wxString& aValue )
    {
        fields.emplace_back( &symbol, FIELD_T::USER, aName );
        fields.back().SetText( aValue );
    }

    wxString Text( const wxString& aName )
    {
        const SCH_FIELD* field = FindField( fields, aName );
        return field ? field->GetText() : wxString();
    }

    LIB_SYMBOL             symbol;
    std::vector<SCH_FIELD> fields;
};

} // namespace


BOOST_AUTO_TEST_SUITE( SimModelText )


BOOST_AUTO_TEST_CASE( AModelIsFoundInItsLibraryWhateverTheirNamesHold )
{
    KI_TEST::SCOPED_LATIN1_LOCALE latin1;
    NAMED_LIBRARY                 library;

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_LIBRARY_FIELD, library.path );
    symbol.Set( SIM_NAME_FIELD, library.model );

    WX_STRING_REPORTER reporter;
    SIM_LIB_MGR        manager( nullptr );

    SIM_LIBRARY::MODEL model = manager.CreateModel( symbol.fields, true, 0, c_pins, reporter );

    BOOST_CHECK_MESSAGE( !reporter.HasMessage(), reporter.GetMessages().utf8_string() );
    BOOST_CHECK_EQUAL( model.name, library.model.utf8_string() );
    BOOST_CHECK( model.model.GetBaseModel() );

    // Writing the model back leaves the fields which name it alone
    model.model.WriteFields( symbol.fields );
    BOOST_CHECK( symbol.Text( SIM_LIBRARY_FIELD ) == library.path );
    BOOST_CHECK( symbol.Text( SIM_NAME_FIELD ) == library.model );
}


BOOST_AUTO_TEST_CASE( ALibraryIncludesAFileNamedBeyondLatin1 )
{
    KI_TEST::SCOPED_LATIN1_LOCALE latin1;
    NAMED_LIBRARY                 library;
    const wxString                outer = library.folder + wxS( "/outer.lib" );

    writeFile( outer, wxS( ".include \"" ) + c_omega + wxS( ".lib\"\n" ) );

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_LIBRARY_FIELD, outer );
    symbol.Set( SIM_NAME_FIELD, library.model );

    WX_STRING_REPORTER reporter;
    SIM_LIB_MGR        manager( nullptr );

    SIM_LIBRARY::MODEL model = manager.CreateModel( symbol.fields, true, 0, c_pins, reporter );

    BOOST_CHECK_MESSAGE( !reporter.HasMessage(), reporter.GetMessages().utf8_string() );
    BOOST_CHECK( model.model.GetBaseModel() );
}


BOOST_AUTO_TEST_CASE( ParametersAreReadAndWrittenAsTheyAre )
{
    const wxString libraryPath = c_accented + c_omega + wxS( ".lib" );
    // Written back without the quotes which they do not need
    const wxString params = wxS( "type=X model=" ) + c_accented + c_omega + wxS( " lib=" ) + libraryPath;

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_DEVICE_FIELD, wxS( "SPICE" ) );
    symbol.Set( SIM_PARAMS_FIELD, params );

    WX_STRING_REPORTER         reporter;
    std::unique_ptr<SIM_MODEL> model = SIM_MODEL::Create( symbol.fields, false, 0, c_pins, reporter );

    BOOST_CHECK_MESSAGE( !reporter.HasMessage(), reporter.GetMessages().utf8_string() );

    // The netlist includes the library the parameters name
    std::vector<wxString> includes = model->GetSpiceIncludes( SPICE_ITEM(), nullptr, reporter );
    BOOST_REQUIRE_EQUAL( includes.size(), 1 );
    BOOST_CHECK_MESSAGE( includes[0] == libraryPath, "includes " << includes[0].utf8_string() );

    model->WriteFields( symbol.fields );
    BOOST_CHECK_MESSAGE( symbol.Text( SIM_PARAMS_FIELD ) == params,
                         "written as " << symbol.Text( SIM_PARAMS_FIELD ).utf8_string() );
}


BOOST_AUTO_TEST_CASE( AValueWhichStandsForAModelIsInferredAsItIs )
{
    const wxString value = wxS( "V(" ) + c_omega + c_accented + wxS( ")*2" );

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_VALUE_FIELD, value );

    wxString deviceType;
    wxString modelType;
    wxString modelParams;
    wxString pinMap;

    BOOST_REQUIRE( SIM_MODEL::InferSimModel( wxS( "R" ), c_pins, &symbol.fields, false, 0,
                                             SIM_VALUE_GRAMMAR::NOTATION::SI, &deviceType, &modelType, &modelParams,
                                             &pinMap ) );
    BOOST_CHECK_MESSAGE( modelParams == wxS( "r=\"" ) + value + wxS( "\"" ), modelParams.utf8_string() );
}


BOOST_AUTO_TEST_CASE( ASourcesValueIsInferredAsItIs )
{
    const wxString value = wxS( "SIN(0 1 1k) " ) + c_omega + c_accented;
    const wxString params = wxS( "x=" ) + c_omega;

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_VALUE_FIELD, value );
    symbol.Set( SIM_PARAMS_FIELD, params );

    wxString deviceType;
    wxString modelType;
    wxString modelParams;
    wxString pinMap;

    BOOST_REQUIRE( SIM_MODEL::InferSimModel( wxS( "V" ), c_pins, &symbol.fields, false, 0,
                                             SIM_VALUE_GRAMMAR::NOTATION::SI, &deviceType, &modelType, &modelParams,
                                             &pinMap ) );
    BOOST_CHECK_MESSAGE( modelParams == wxS( "dc=\"" ) + value + wxS( "\" " ) + params, modelParams.utf8_string() );
}


BOOST_AUTO_TEST_CASE( AnInferredModelTakesPinNumbersBeyondTheCharacterSet )
{
    const std::vector<wxString> pins = { c_accented + wxS( "1" ), c_omega + wxS( "2" ) };

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    for( const wxString& reference : { wxString( wxS( "R" ) ), wxString( wxS( "V" ) ) } )
    {
        SYMBOL_FIELDS symbol;
        symbol.Set( SIM_VALUE_FIELD, wxS( "5" ) );

        wxString deviceType;
        wxString modelType;
        wxString modelParams;
        wxString pinMap;

        BOOST_REQUIRE( SIM_MODEL::InferSimModel( reference, pins, &symbol.fields, false, 0,
                                                 SIM_VALUE_GRAMMAR::NOTATION::SI, &deviceType, &modelType, &modelParams,
                                                 &pinMap ) );
        BOOST_CHECK_MESSAGE( pinMap == pins[0] + wxS( "=+ " ) + pins[1] + wxS( "=-" ), pinMap.utf8_string() );
    }
}


BOOST_AUTO_TEST_CASE( ASubcircuitKeepsItsPinNumbersAndItsName )
{
    KI_TEST::SCOPED_LATIN1_LOCALE latin1;
    NAMED_LIBRARY                 library;
    const wxString                subcircuit = wxS( "s" ) + c_omega;
    const std::vector<wxString>   pins = { c_accented + wxS( "1" ), c_omega + wxS( "2" ) };

    writeFile( library.path, wxS( ".subckt " ) + subcircuit + wxS( " a" ) + c_omega + wxS( " b\n.ends\n" ) );

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_LIBRARY_FIELD, library.path );
    symbol.Set( SIM_NAME_FIELD, subcircuit );

    const wxString modelPin = wxS( "a" ) + c_omega;
    symbol.Set( SIM_PINS_FIELD, pins[0] + wxS( "=" ) + modelPin + wxS( " " ) + pins[1] + wxS( "=b" ) );

    WX_STRING_REPORTER reporter;
    SIM_LIB_MGR        manager( nullptr );

    SIM_LIBRARY::MODEL model = manager.CreateModel( symbol.fields, true, 0, pins, reporter );

    BOOST_CHECK_MESSAGE( !reporter.HasMessage(), reporter.GetMessages().utf8_string() );

    // The pin map gives each of the subcircuit's pins the symbol's pin it names
    BOOST_REQUIRE_EQUAL( model.model.GetPinCount(), 2 );
    BOOST_CHECK( model.model.GetPins()[0].get().symbolPinNumber == pins[0] );
    BOOST_CHECK( model.model.GetPins()[1].get().symbolPinNumber == pins[1] );
    BOOST_CHECK( model.model.GetPins()[0].get().modelPinName == modelPin.utf8_string() );

    const SIM_MODEL* base = manager.GetLibraries().begin()->second.get().FindModel( subcircuit.utf8_string() );
    BOOST_REQUIRE( base );

    // A wrapper which repeats it for each unit of a symbol names it, and its pins, as the library does
    const std::vector<UNIT_PIN_MAP> units = { { 1, { { pins[0], wxS( "a" ) + c_omega }, { pins[1], wxS( "b" ) } } } };

    SIM_MODEL_MULTIUNIT wrapper( *base, subcircuit, units, {} );
    const std::string   lines = wrapper.SpiceGenerator().ModelLine( SPICE_ITEM() );

    BOOST_CHECK_MESSAGE( lines.find( " " + subcircuit.utf8_string() + "\n" ) != std::string::npos, lines );
}


BOOST_AUTO_TEST_CASE( AModelWithNoPinMapTakesTheSymbolsPinNumbersAsTheyAre )
{
    const std::vector<wxString> pins = { c_accented + wxS( "1" ), c_omega + wxS( "2" ) };

    KI_TEST::SCOPED_LATIN1_LOCALE latin1;

    SYMBOL_FIELDS symbol;
    symbol.Set( SIM_DEVICE_FIELD, wxS( "R" ) );

    WX_STRING_REPORTER         reporter;
    std::unique_ptr<SIM_MODEL> model = SIM_MODEL::Create( symbol.fields, false, 0, pins, reporter );

    BOOST_REQUIRE_EQUAL( model->GetPinCount(), 2 );
    BOOST_CHECK( model->GetPins()[0].get().symbolPinNumber == pins[0] );
    BOOST_CHECK( model->GetPins()[1].get().symbolPinNumber == pins[1] );
    BOOST_CHECK_EQUAL( model->FindModelPinIndex( pins[1] ), 1 );
}


BOOST_AUTO_TEST_CASE( AnIbisLibraryNamedBeyondLatin1IsRead )
{
    KI_TEST::SCOPED_LATIN1_LOCALE latin1;
    NAMED_LIBRARY                 library;
    const wxString                ibis = library.folder + wxS( "/" ) + c_omega + wxS( ".ibs" );

    BOOST_REQUIRE(
            wxCopyFile( wxString::FromUTF8( KI_TEST::GetEeschemaTestDataDir() ) + wxS( "ibis_v5_1.ibs" ), ibis ) );

    WX_STRING_REPORTER reporter;
    SIM_LIB_MGR        manager( nullptr );

    manager.SetLibrary( ibis, reporter );

    BOOST_CHECK_MESSAGE( !reporter.HasMessageOfSeverity( RPT_SEVERITY_ERROR ), reporter.GetMessages().utf8_string() );
    BOOST_REQUIRE_EQUAL( manager.GetLibraries().size(), 1 );
    BOOST_CHECK( !manager.GetLibraries().begin()->second.get().GetModels().empty() );
}


BOOST_AUTO_TEST_CASE( AnOldLibrarySimulationModelKeepsItsLibraryAndName )
{
    KI_TEST::SCOPED_LATIN1_LOCALE latin1;
    NAMED_LIBRARY                 library;

    LIB_SYMBOL symbol( wxS( "symbol" ), nullptr );
    symbol.GetReferenceField().SetText( wxS( "R" ) );

    const std::vector<std::pair<wxString, wxString>> old = { { wxS( "Spice_Primitive" ), wxS( "R" ) },
                                                             { wxS( "Spice_Model" ), library.model },
                                                             { wxS( "Spice_Lib_File" ), library.path } };

    for( const auto& [name, value] : old )
    {
        SCH_FIELD* field = new SCH_FIELD( &symbol, FIELD_T::USER, name );
        field->SetText( value );
        symbol.AddField( field );
    }

    SIM_MODEL::MigrateSimModel<LIB_SYMBOL>( symbol, nullptr );

    SCH_FIELD* libraryField = symbol.GetField( SIM_LIBRARY_FIELD );
    SCH_FIELD* nameField = symbol.GetField( SIM_NAME_FIELD );

    BOOST_REQUIRE( libraryField && nameField );
    BOOST_CHECK( libraryField->GetText() == library.path );
    BOOST_CHECK( nameField->GetText() == library.model );
}


BOOST_AUTO_TEST_SUITE_END()

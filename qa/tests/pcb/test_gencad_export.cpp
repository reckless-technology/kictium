/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/file_utils.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

#include <cli/exit_codes.h>
#include <jobs/job_export_pcb_gencad.h>
#include <pcbnew_jobs_handler.h>
#include <pcb_utils/board_file_utils.h>
#include <board.h>
#include <exporters/export_gencad_writer.h>
#include <footprint.h>
#include <pad.h>

#include <wx/string.h>


BOOST_AUTO_TEST_CASE( ExportGencadWithFilename )
{
    PCBNEW_JOBS_HANDLER handler( nullptr );

    const std::filesystem::path boardPath =
            std::filesystem::path( KI_TEST::GetPcbnewTestDataDir() ) / "api_kitchen_sink.kicad_pcb";

    BOOST_REQUIRE( std::filesystem::exists( boardPath ) );

    KI_TEST::SCOPED_TEMP_DIR    outputRoot( wxS( "kicad_gencad_export_test" ) );
    const std::filesystem::path outputPath = outputRoot.Path() / "test_output.cad";

    auto gencadJob = std::make_unique<JOB_EXPORT_PCB_GENCAD>();
    gencadJob->m_filename = KI_TEST::ToWxPath( boardPath );
    gencadJob->SetConfiguredOutputPath( KI_TEST::ToWxPath( outputPath ) );

    int result = handler.JobExportGencad( gencadJob.get() );
    BOOST_CHECK_EQUAL( result, CLI::EXIT_CODES::OK );

    BOOST_CHECK( std::filesystem::exists( outputPath ) );
    BOOST_CHECK( std::filesystem::is_regular_file( outputPath ) );
}


// Two pads alike in everything but the side of the board are two padstacks: one on top, one on the bottom
BOOST_AUTO_TEST_CASE( ExportGencadKeepsPadsOnOppositeSidesApart )
{
    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    footprint->SetReference( wxS( "U1" ) );

    auto addPad = [&]( const wxString& aNumber, PCB_LAYER_ID aCopper, PCB_LAYER_ID aMask, int aX )
    {
        PAD* pad = new PAD( footprint );
        pad->SetNumber( aNumber );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( LSET( { aCopper, aMask } ) );
        pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
        pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aX ), 0 ) );
        footprint->Add( pad );
    };

    addPad( wxS( "1" ), F_Cu, F_Mask, 0 );
    addPad( wxS( "2" ), B_Cu, B_Mask, 3 );
    board.Add( footprint );

    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_sides" ) );
    const std::filesystem::path path = directory.Path() / "sides.cad";

    GENCAD_EXPORTER exporter( &board );
    BOOST_REQUIRE( exporter.WriteFile( KI_TEST::ToWxPath( path ) ) );

    std::ifstream     in( path );
    std::stringstream text;
    text << in.rdbuf();

    // The layers each pin's padstack puts copper on
    std::map<std::string, std::string> padstackLayers;
    std::map<std::string, std::string> pinPadstack;
    std::string                        line;
    std::string                        current;

    while( std::getline( text, line ) )
    {
        std::istringstream words( line );
        std::string        first;
        std::string        second;
        std::string        third;
        words >> first >> second >> third;

        if( first == "PADSTACK" )
            current = second;
        else if( first == "$ENDPADSTACKS" )
            current.clear();
        else if( first == "PAD" && !current.empty() )
            padstackLayers[current] += third + " ";
        else if( first == "PIN" )
            pinPadstack[second] = third;
    }

    BOOST_CHECK_EQUAL( padstackLayers[pinPadstack["\"1\""]], "TOP " );
    BOOST_CHECK_EQUAL( padstackLayers[pinPadstack["\"2\""]], "BOTTOM " );
}


// Footprints of one library name, alike but for which pad has which number, are two shapes (#1225)
BOOST_AUTO_TEST_CASE( ExportGencadKeepsRenumberedFootprintsApart )
{
    BOARD board;

    // Pads of 1 mm at the origin and 2 mm to its right, numbered as given
    auto addFootprint = [&]( const wxString& aReference, const wxString& aNear, const wxString& aFar, int aY )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxS( "library" ), wxS( "two_pads" ) ) );
        footprint->SetReference( aReference );
        footprint->SetPosition( VECTOR2I( 0, pcbIUScale.mmToIU( aY ) ) );

        auto addPad = [&]( const wxString& aNumber, int aX, int aSize )
        {
            PAD* pad = new PAD( footprint );
            pad->SetNumber( aNumber );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetLayerSet( LSET( { F_Cu, F_Mask } ) );
            pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
            pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( aSize ), pcbIUScale.mmToIU( aSize ) ) );
            pad->SetPosition( footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( aX ), 0 ) );
            footprint->Add( pad );
        };

        addPad( aNear, 0, 1 );
        addPad( aFar, 4, 2 );
        board.Add( footprint );
    };

    addFootprint( wxS( "U1" ), wxS( "1" ), wxS( "2" ), 0 );
    addFootprint( wxS( "U2" ), wxS( "2" ), wxS( "1" ), 10 );

    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_renumbered" ) );
    const std::filesystem::path path = directory.Path() / "renumbered.cad";

    GENCAD_EXPORTER exporter( &board );
    BOOST_REQUIRE( exporter.WriteFile( KI_TEST::ToWxPath( path ) ) );

    std::ifstream in( path );
    std::string   line;
    std::string   shape;
    std::string   component;

    // Which pin names each shape has at the origin, and which shape each component takes
    std::map<std::string, std::string> nearPin;
    std::map<std::string, std::string> componentShape;

    while( std::getline( in, line ) )
    {
        std::istringstream words( line );
        std::string        first;
        std::string        second;
        std::string        third;
        std::string        x;
        words >> first >> second >> third >> x;

        if( first == "SHAPE" && component.empty() )
            shape = second;
        else if( first == "PIN" && std::stod( x ) == 0.0 )
            nearPin[shape] = second;
        else if( first == "COMPONENT" )
            component = second;
        else if( first == "SHAPE" )
            componentShape[component] = second;
    }

    BOOST_CHECK_EQUAL( nearPin[componentShape["\"U1\""]], "\"1\"" );
    BOOST_CHECK_EQUAL( nearPin[componentShape["\"U2\""]], "\"2\"" );
}

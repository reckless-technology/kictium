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
#include <qa_utils/wx_utils/latin1_locale.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include <cli/exit_codes.h>
#include <jobs/job_export_pcb_gencad.h>
#include <pcbnew_jobs_handler.h>
#include <pcb_utils/board_file_utils.h>
#include <board.h>
#include <exporters/export_gencad_writer.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <reporter.h>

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

    GENCAD_EXPORTER    exporter( &board );
    WX_STRING_REPORTER reporter;
    exporter.SetReporter( &reporter );

    const bool isWritten = exporter.WriteFile( KI_TEST::ToWxPath( path ) );
    BOOST_REQUIRE_MESSAGE( isWritten, reporter.GetMessages().utf8_string() );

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


// A board of footprints of one pad each, of the references given, exported with a shape for each footprint
static std::string exportIndividualShapes( const std::vector<wxString>& aReferences )
{
    BOARD board;
    int   y = 0;

    for( const wxString& reference : aReferences )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( wxS( "library" ), wxS( "one_pad" ) ) );
        footprint->SetReference( reference );
        footprint->SetPosition( VECTOR2I( 0, pcbIUScale.mmToIU( y += 10 ) ) );

        PAD* pad = new PAD( footprint );
        pad->SetNumber( wxS( "1" ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( LSET( { F_Cu, F_Mask } ) );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
        pad->SetPosition( footprint->GetPosition() );
        footprint->Add( pad );
        board.Add( footprint, ADD_MODE::APPEND );
    }

    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_individual" ) );
    const std::filesystem::path path = directory.Path() / "individual.cad";

    GENCAD_EXPORTER exporter( &board );
    exporter.UseIndividualShapes( true );
    BOOST_REQUIRE( exporter.WriteFile( KI_TEST::ToWxPath( path ) ) );

    std::ifstream     in( path );
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}


/// The names which follow aKeyword at the start of a line between aSection's start and end
static std::vector<std::string> sectionNames( const std::string& aText, const std::string& aSection,
                                              const std::string& aKeyword )
{
    std::istringstream       lines( aText );
    std::string              line;
    std::vector<std::string> names;
    bool                     isInside = false;

    while( std::getline( lines, line ) )
    {
        if( line == "$" + aSection )
            isInside = true;
        else if( line == "$END" + aSection )
            isInside = false;
        else if( isInside && line.starts_with( aKeyword + " \"" ) )
            names.push_back(
                    line.substr( aKeyword.size() + 2, line.find( '"', aKeyword.size() + 2 ) - aKeyword.size() - 2 ) );
    }

    return names;
}


// Footprints which share a reference have shapes of their own names (#1284)
BOOST_AUTO_TEST_CASE( ExportGencadNamesEachIndividualShapeApart )
{
    const std::string text = exportIndividualShapes( { wxS( "H1" ), wxS( "H1" ), wxS( "H1_0" ), wxS( "H1" ) } );

    std::vector<std::string> shapes = sectionNames( text, "SHAPES", "SHAPE" );
    std::vector<std::string> placed = sectionNames( text, "COMPONENTS", "SHAPE" );

    BOOST_CHECK_EQUAL( shapes.size(), 4 );
    BOOST_CHECK_EQUAL( std::set<std::string>( shapes.begin(), shapes.end() ).size(), 4 );
    BOOST_CHECK( placed == shapes );

    // A footprint's own reference is never taken for another's
    BOOST_CHECK_EQUAL( shapes[2], "H1_0" );
}


// Every component's device is defined, also with a shape for each footprint (#1284)
BOOST_AUTO_TEST_CASE( ExportGencadDefinesTheDevicesOfIndividualShapes )
{
    const std::string text = exportIndividualShapes( { wxS( "R1" ), wxS( "R2" ) } );

    std::vector<std::string> devices = sectionNames( text, "DEVICES", "DEVICE" );
    std::vector<std::string> used = sectionNames( text, "COMPONENTS", "DEVICE" );

    BOOST_CHECK_EQUAL( used.size(), 2 );
    BOOST_CHECK( devices == used );
}


struct GENCAD_PART
{
    wxString reference;
    wxString value;
    wxString library;
};


// The export with shared shapes of one-pad footprints, all on one net
static std::string exportSharedShapes( const std::vector<GENCAD_PART>& aParts )
{
    BOARD         board;
    NETINFO_ITEM* net = new NETINFO_ITEM( &board, wxS( "GND" ) );
    int           y = 0;

    board.Add( net );

    for( const GENCAD_PART& part : aParts )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetFPID( LIB_ID( part.library, wxS( "one_pad" ) ) );
        footprint->SetReference( part.reference );
        footprint->SetValue( part.value );
        footprint->SetPosition( VECTOR2I( 0, pcbIUScale.mmToIU( y += 10 ) ) );

        PAD* pad = new PAD( footprint );
        pad->SetNumber( wxS( "1" ) );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( LSET( { F_Cu, F_Mask } ) );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
        pad->SetPosition( footprint->GetPosition() );
        pad->SetNet( net );
        footprint->Add( pad );
        board.Add( footprint, ADD_MODE::APPEND );
    }

    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_shared" ) );
    const std::filesystem::path path = directory.Path() / "shared.cad";

    GENCAD_EXPORTER    exporter( &board );
    WX_STRING_REPORTER reporter;
    exporter.SetReporter( &reporter );

    const bool isWritten = exporter.WriteFile( KI_TEST::ToWxPath( path ) );
    BOOST_REQUIRE_MESSAGE( isWritten, reporter.GetMessages().utf8_string() );

    std::ifstream     in( path );
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}


/// The aKeyword line of each device, by the device's name
static std::map<std::string, std::string> deviceLines( const std::string& aText, const std::string& aKeyword )
{
    std::istringstream                 lines( aText );
    std::string                        line;
    std::string                        device;
    std::map<std::string, std::string> found;

    while( std::getline( lines, line ) )
    {
        if( line.starts_with( "DEVICE \"" ) )
            device = line.substr( 8, line.size() - 9 );
        else if( line.starts_with( aKeyword + " \"" ) )
            found[device] = line.substr( aKeyword.size() + 2, line.size() - aKeyword.size() - 3 );
    }

    return found;
}


// Footprints of one shape and different values name devices of their own values (#1293)
BOOST_AUTO_TEST_CASE( ExportGencadGivesEachValueItsDevice )
{
    const std::string text = exportSharedShapes( { { wxS( "R1" ), wxS( "10k" ), wxS( "library" ) },
                                                   { wxS( "R2" ), wxS( "100k" ), wxS( "library" ) },
                                                   { wxS( "R3" ), wxS( "10k" ), wxS( "library" ) } } );

    std::vector<std::string>           used = sectionNames( text, "COMPONENTS", "DEVICE" );
    std::map<std::string, std::string> parts = deviceLines( text, "PART" );

    BOOST_REQUIRE_EQUAL( used.size(), 3 );
    BOOST_CHECK_EQUAL( parts[used[0]], "10k" );
    BOOST_CHECK_EQUAL( parts[used[1]], "100k" );
    BOOST_CHECK_EQUAL( parts[used[2]], "10k" );
    BOOST_CHECK_EQUAL( used[0], used[2] );
    BOOST_CHECK_EQUAL( sectionNames( text, "DEVICES", "DEVICE" ).size(), 2 );

    // One shape serves them all
    BOOST_CHECK_EQUAL( sectionNames( text, "SHAPES", "SHAPE" ).size(), 1 );
}


// Footprints of two libraries and one geometry each keep their own shape and package (#1293)
BOOST_AUTO_TEST_CASE( ExportGencadKeepsAlikeFootprintsOfTwoLibrariesApart )
{
    const std::string text = exportSharedShapes(
            { { wxS( "R1" ), wxS( "1" ), wxS( "first" ) }, { wxS( "C1" ), wxS( "1" ), wxS( "second" ) } } );

    std::vector<std::string>           placed = sectionNames( text, "COMPONENTS", "SHAPE" );
    std::vector<std::string>           used = sectionNames( text, "COMPONENTS", "DEVICE" );
    std::map<std::string, std::string> packages = deviceLines( text, "PACKAGE" );

    BOOST_CHECK( placed == sectionNames( text, "SHAPES", "SHAPE" ) );
    BOOST_REQUIRE_EQUAL( used.size(), 2 );
    BOOST_CHECK_EQUAL( packages[used[0]], "first:one_pad" );
    BOOST_CHECK_EQUAL( packages[used[1]], "second:one_pad" );
}


// No two components have one name, in the placements or in the netlist (#1293)
BOOST_AUTO_TEST_CASE( ExportGencadNamesEachComponentApart )
{
    const std::string text = exportSharedShapes( { { wxS( "H1" ), wxS( "hole" ), wxS( "library" ) },
                                                   { wxS( "H1" ), wxS( "hole" ), wxS( "library" ) },
                                                   { wxS( "H1_0" ), wxS( "hole" ), wxS( "library" ) } } );

    std::vector<std::string> components = sectionNames( text, "COMPONENTS", "COMPONENT" );

    BOOST_REQUIRE_EQUAL( components.size(), 3 );
    BOOST_CHECK_EQUAL( components[0], "H1" );
    BOOST_CHECK_EQUAL( components[2], "H1_0" );
    BOOST_CHECK_EQUAL( std::set<std::string>( components.begin(), components.end() ).size(), 3 );

    std::vector<std::string> nodes = sectionNames( text, "SIGNALS", "NODE" );
    std::sort( nodes.begin(), nodes.end() );
    std::sort( components.begin(), components.end() );
    BOOST_CHECK( nodes == components );
}


// A failed export says why (#1304)
BOOST_AUTO_TEST_CASE( ExportGencadSaysWhyItFailed )
{
    BOARD                       board;
    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_failed" ) );
    const std::filesystem::path path = directory.Path() / "no_such_directory" / "failed.cad";

    GENCAD_EXPORTER    exporter( &board );
    WX_STRING_REPORTER reporter;
    exporter.SetReporter( &reporter );

    BOOST_CHECK( !exporter.WriteFile( KI_TEST::ToWxPath( path ) ) );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "GenCAD export failed." ) ),
                         reporter.GetMessages().utf8_string() );
}


// The export's warnings go to its reporter, not past it into the log (#1304)
BOOST_AUTO_TEST_CASE( ExportGencadReportsAMalformedOutline )
{
    BOARD                       board;
    KI_TEST::SCOPED_TEMP_DIR    directory( wxS( "gencad_outline" ) );
    const std::filesystem::path path = directory.Path() / "no_outline.cad";

    GENCAD_EXPORTER    exporter( &board );
    WX_STRING_REPORTER reporter;
    exporter.SetReporter( &reporter );

    BOOST_CHECK( exporter.WriteFile( KI_TEST::ToWxPath( path ) ) );
    BOOST_CHECK_MESSAGE( reporter.GetMessages().Contains( wxS( "Board outline is malformed" ) ),
                         reporter.GetMessages().utf8_string() );
}


// Letters beyond ASCII are kept and numbered under any character set (#1293); this can only fail on macOS
BOOST_AUTO_TEST_CASE( ExportGencadKeepsLettersBeyondAscii )
{
    // In UTF-8; the F stands apart so that it is not read as part of the escape before it
    const std::string kiloOhm = "10 k\xce\xa9";
    const std::string microFarad = "4.7 \xc2\xb5"
                                   "F";
    const std::string megaOhm = "1 M\xce\xa9";
    const wxString    ohm = wxString::FromUTF8( "\xce\xa9" );
    std::string       text;

    {
        // The guard puts the locale back even when the export fails, so that no later test runs in "C"
        KI_TEST::SCOPED_LATIN1_LOCALE latin1;

        text = exportSharedShapes( { { ohm, wxString::FromUTF8( kiloOhm ), wxS( "library" ) },
                                     { ohm, wxString::FromUTF8( microFarad ), wxS( "library" ) },
                                     { ohm, wxString::FromUTF8( megaOhm ), wxS( "library" ) } } );
    }

    std::vector<std::string>           components = sectionNames( text, "COMPONENTS", "COMPONENT" );
    std::vector<std::string>           used = sectionNames( text, "COMPONENTS", "DEVICE" );
    std::map<std::string, std::string> parts = deviceLines( text, "PART" );

    BOOST_REQUIRE_EQUAL( components.size(), 3 );
    BOOST_CHECK_EQUAL( std::set<std::string>( components.begin(), components.end() ).size(), 3 );

    BOOST_REQUIRE_EQUAL( used.size(), 3 );
    BOOST_CHECK_EQUAL( parts[used[0]], kiloOhm );
    BOOST_CHECK_EQUAL( parts[used[1]], microFarad );
    BOOST_CHECK_EQUAL( parts[used[2]], megaOhm );

    std::vector<std::string> nodes = sectionNames( text, "SIGNALS", "NODE" );
    std::sort( nodes.begin(), nodes.end() );
    std::sort( components.begin(), components.end() );
    BOOST_CHECK( nodes == components );
}

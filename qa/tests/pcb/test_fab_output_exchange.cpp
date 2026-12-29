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
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * What the ODB++ and IPC-2581 exports say about vias, pins and text.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <filesystem>
#include <map>
#include <set>

#include <wx/xml/xml.h>

#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb/pcb_io/ipc2581/pcb_io_ipc2581.h>

#include "fab_output_test_utils.h"
#include "pcb_io/odbpp/odb_test_utils.h"

BOOST_AUTO_TEST_SUITE( FabOutputExchange )


/// Export to IPC-2581 revision C and return the text
static std::string ipc2581( BOARD& aBoard )
{
    const wxString              path = wxFileName::CreateTempFileName( wxT( "kicad_fab_ipc2581" ) );
    std::map<std::string, UTF8> properties = { { "units", "mm" }, { "version", "C" }, { "sigfig", "3" } };
    PCB_IO_IPC2581              exporter;
    exporter.SaveBoard( path, aBoard, &properties );
    return FAB_TEST::ReadAndRemove( path );
}


/// The .geometry texts of the features in one ODB++ layer
static std::set<std::string> geometryNames( const std::filesystem::path& aRoot, const wxString& aLayer )
{
    ODB_PRODUCT                        product( aRoot );
    const wxString                     file = product.LayerFile( aLayer, wxS( "features" ) );
    std::string                        nameIndex;
    std::map<std::string, std::string> texts;
    std::vector<std::string>           records;

    for( const std::string& line : ReadLines( std::filesystem::path( file.ToStdString() ) ) )
    {
        const size_t space = line.find( ' ' );

        if( line.rfind( '@', 0 ) == 0 && line.substr( space + 1 ) == ".geometry" )
            nameIndex = line.substr( 1, space - 1 );
        else if( line.rfind( '&', 0 ) == 0 )
            texts[line.substr( 1, space - 1 )] = line.substr( space + 1 );
        else if( line.find( ';' ) != std::string::npos )
            records.push_back( line );
    }

    std::set<std::string> names;

    for( const std::string& record : records )
    {
        std::string attributes = "," + record.substr( record.find( ';' ) + 1 ) + ",";
        size_t      at = attributes.find( "," + nameIndex + "=" );

        if( at == std::string::npos )
            continue;

        at += nameIndex.size() + 2;
        names.insert( texts[attributes.substr( at, attributes.find_first_of( ",;", at ) - at )] );
    }

    return names;
}


BOOST_AUTO_TEST_CASE( OdbViasOfDifferentPadstacksHaveDifferentGeometryNames )
{
    BOARD board;
    board.SetCopperLayerCount( 4 );

    auto addVia = [&]( int aColumn, double aDrill, PCB_LAYER_ID aBottom )
    {
        PCB_VIA* via = new PCB_VIA( &board );
        via->SetViaType( aBottom == B_Cu ? VIATYPE::THROUGH : VIATYPE::BLIND );
        via->SetLayerPair( F_Cu, aBottom );
        via->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aColumn ), pcbIUScale.mmToIU( 10 ) ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, pcbIUScale.mmToIU( 0.8 ) );
        via->SetDrill( pcbIUScale.mmToIU( aDrill ) );
        board.Add( via );
    };

    // The same ring on all four; two are alike, one has another drill and one stops at In1
    addVia( 10, 0.4, B_Cu );
    addVia( 20, 0.4, B_Cu );
    addVia( 30, 0.3, B_Cu );
    addVia( 40, 0.4, In1_Cu );

    KI_TEST::SCOPED_TEMP_DIR    dir( wxT( "kicad_fab_odb" ) );
    const std::filesystem::path root = ExportOdb( board, dir.Path() );

    BOOST_CHECK_EQUAL( geometryNames( root, wxS( "f.cu" ) ).size(), 3 );
}


/// A footprint with two SMD pads and, between them, a paste opening that has no copper and no number
static void addPartWithPasteOpening( BOARD& aBoard )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetReference( wxT( "U1" ) );
    footprint->SetFPID( LIB_ID( wxT( "lib" ), wxT( "part" ) ) );
    aBoard.Add( footprint );

    auto addPad = [&]( const wxString& aNumber, double aX, const LSET& aLayers )
    {
        PAD* pad = new PAD( footprint );
        pad->SetNumber( aNumber );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetLayerSet( aLayers );
        pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 1 ), pcbIUScale.mmToIU( 1 ) ) );
        pad->SetPosition( VECTOR2I( pcbIUScale.mmToIU( aX ), 0 ) );
        footprint->Add( pad );
    };

    addPad( wxT( "1" ), 0.0, PAD::SMDMask() );
    addPad( wxEmptyString, 2.0, LSET( { F_Paste } ) );
    addPad( wxT( "2" ), 5.0, PAD::SMDMask() );
}


BOOST_AUTO_TEST_CASE( PasteOpeningIsNoPin )
{
    BOARD board;
    addPartWithPasteOpening( board );

    KI_TEST::SCOPED_TEMP_DIR    dir( wxT( "kicad_fab_odb" ) );
    const std::filesystem::path root = ExportOdb( board, dir.Path() );

    int  pins = 0;
    bool isPitchFiveMm = false;

    for( const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator( root ) )
    {
        if( entry.path().filename() != "data" || entry.path().parent_path().filename() != "eda" )
            continue;

        for( const std::string& line : ReadLines( entry.path() ) )
        {
            const std::vector<std::string> fields = ReadLineFields( line );

            if( line.rfind( "PIN ", 0 ) == 0 )
                pins++;
            else if( line.rfind( "PKG ", 0 ) == 0 && fields.size() > 2 )
                isPitchFiveMm = std::stod( fields[2] ) > 4.99;
        }
    }

    BOOST_CHECK_EQUAL( pins, 2 );
    BOOST_CHECK( isPitchFiveMm );

    // The opening is still on the paste layer
    const wxString paste = ODB_PRODUCT( root ).LayerFile( wxS( "f.paste" ), wxS( "features" ) );
    int            flashes = 0;

    for( const std::string& line : ReadLines( std::filesystem::path( paste.ToStdString() ) ) )
        flashes += line.rfind( "P ", 0 ) == 0 ? 1 : 0;

    BOOST_CHECK_EQUAL( flashes, 3 );

    const std::string xml = ipc2581( board );
    size_t            pinElements = 0;

    for( size_t at = xml.find( "<Pin number" ); at != std::string::npos; at = xml.find( "<Pin number", at + 1 ) )
        pinElements++;

    BOOST_CHECK_EQUAL( pinElements, 2 );
    BOOST_CHECK( xml.find( "pin=\"PAD1\"" ) == std::string::npos );
}


BOOST_AUTO_TEST_CASE( ControlCharactersInTextLeaveTheXmlWellFormed )
{
    BOARD board;
    addPartWithPasteOpening( board );
    board.Footprints().front()->SetValue( wxString::FromUTF8( "10k\x01 1%\x0c"
                                                              "0603" ) );
    board.Footprints().front()->SetLibDescription( wxString::FromUTF8( "resistor\x02" ) );

    const std::string xml = ipc2581( board );

    const wxString path = wxFileName::CreateTempFileName( wxT( "kicad_fab_xml" ) );
    {
        wxFFile file( path, wxT( "wb" ) );
        BOOST_REQUIRE( file.Write( xml.data(), xml.size() ) == xml.size() );
    }

    wxXmlDocument document;
    BOOST_CHECK( document.Load( path ) );
    wxRemoveFile( path );
    BOOST_CHECK( xml.find( "10k 1%0603" ) != std::string::npos );
}


BOOST_AUTO_TEST_SUITE_END()

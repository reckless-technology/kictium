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


BOOST_AUTO_TEST_SUITE_END()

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
 * @file test_altium_damaged_boards.cpp
 *
 * Boards and libraries that are damaged: the import ends with a message, never in a crash or a loop (#1214). The files
 * are made here, by writing a small board and changing a few of its bytes.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include <board.h>
#include <ki_exception.h>
#include <netinfo.h>
#include <pcb_track.h>

#include <wx/filename.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>


namespace
{

constexpr int MM = 1000000;


/// A four-layer board with a track on the bottom layer
std::unique_ptr<BOARD> smallBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 4 );
    board->SetLayerName( B_Cu, wxS( "Signal Bottom" ) );

    // Without a net the import would make a graphic line of the track
    NETINFO_ITEM* net = new NETINFO_ITEM( board.get(), wxS( "NET" ) );
    board->Add( net );

    PCB_TRACK* track = new PCB_TRACK( board.get() );
    track->SetLayer( B_Cu );
    track->SetStart( VECTOR2I( 10 * MM, 10 * MM ) );
    track->SetEnd( VECTOR2I( 20 * MM, 10 * MM ) );
    track->SetWidth( MM / 4 );
    track->SetNet( net );
    board->Add( track );
    return board;
}


std::vector<uint8_t> written( BOARD& aBoard )
{
    return ALTIUM_PCBDOC_WRITER().Serialize( aBoard );
}


/// Replace the one place in \a aBytes that reads \a aFrom by \a aTo, which is as long
void patch( std::vector<uint8_t>& aBytes, const std::string& aFrom, const std::string& aTo )
{
    BOOST_REQUIRE_EQUAL( aFrom.size(), aTo.size() );

    auto first = std::search( aBytes.begin(), aBytes.end(), aFrom.begin(), aFrom.end() );
    BOOST_REQUIRE_MESSAGE( first != aBytes.end(), "not in the file: " + aFrom );
    BOOST_REQUIRE( std::search( first + 1, aBytes.end(), aFrom.begin(), aFrom.end() ) == aBytes.end() );

    std::copy( aTo.begin(), aTo.end(), first );
}


std::unique_ptr<BOARD> load( const std::vector<uint8_t>& aBytes )
{
    const wxString path = wxFileName( wxFileName::GetTempDir(), wxS( "kictium_damaged.PcbDoc" ) ).GetFullPath();

    FILE* file = std::fopen( path.fn_str(), "wb" );
    BOOST_REQUIRE( file );
    BOOST_REQUIRE_EQUAL( std::fwrite( aBytes.data(), 1, aBytes.size(), file ), aBytes.size() );
    std::fclose( file );

    return PCB_IO_ALTIUM_DESIGNER().LoadBoard( path, nullptr );
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumDamagedBoards )


// The list of layers may end on the last layer of the chain, which is then a layer like the others
BOOST_AUTO_TEST_CASE( StackupChainMayEndOnTheLastLayerOfTheList )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    // The list is read for as long as each next layer has a name, so these end it at layer 32, the bottom, and keep the
    // mechanical layers of the second list off its end
    patch( bytes, "|LAYER33NAME=", "|LAYER33NAMX=" );
    patch( bytes, "|LAYERV7_0NAME=", "|LAYERV7_0NAMX=" );

    std::unique_ptr<BOARD> board = load( bytes );

    BOOST_REQUIRE( board );
    BOOST_CHECK_EQUAL( board->GetCopperLayerCount(), 4 );
    BOOST_CHECK_EQUAL( board->GetLayerName( B_Cu ), wxString( wxS( "Signal Bottom" ) ) );
    BOOST_REQUIRE_EQUAL( board->Tracks().size(), 1 );
    BOOST_CHECK_EQUAL( board->Tracks().front()->GetLayer(), B_Cu );
}


BOOST_AUTO_TEST_CASE( StackupChainThatNamesNoSuchLayerIsAnError )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    patch( bytes, "NEXT=32|", "NEXT=99|" );

    BOOST_CHECK_THROW( load( bytes ), IO_ERROR );
}


BOOST_AUTO_TEST_CASE( StackupChainThatComesBackIsAnError )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    patch( bytes, "NEXT=32|", "NEXT=01|" );

    BOOST_CHECK_THROW( load( bytes ), IO_ERROR );
}


BOOST_AUTO_TEST_SUITE_END()

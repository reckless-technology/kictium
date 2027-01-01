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

#include <fstream>
#include <functional>
#include <sstream>
#include <string>

#include <board.h>
#include <board_commit.h>
#include <footprint.h>
#include <locale_io.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_shape.h>
#include <pcb_track.h>
#include <pcb_utils/board_test_utils.h>
#include <qa_utils/file_utils.h>
#include <specctra_import_export/specctra.h>
#include <tool/tool_manager.h>

using namespace DSN;


namespace
{

const char* const SESSION_TEXT = R"ses(# A comment, as the routers write
(session small.ses
  (base_design small.dsn)
  (placement
    (resolution um 10)
    (component TestPoint:Pad
      (place J1 0 0 front 0)
    )
  )
  (was_is
  )
  (routes
    (resolution um 10)
    (parser
      (host_cad "KiCad's Pcbnew")
      (host_version 9.0)
    )
    (library_out
      (padstack "Via[0-1]_600:300_um"
        (shape
          (circle F.Cu 6000)
        )
        (shape
          (circle B.Cu 6000)
        )
        (attach off)
      )
    )
    (network_out
      (net "GND"
        (wire (path "F.Cu" 1600 500000 0 1500000 0))
        (via "Via[0-1]_600:300_um" 1500000 0)
      )
    )
  )
)
)ses";


void addOutline( BOARD& aBoard )
{
    const VECTOR2I corners[4] = { { 0, 0 },
                                  { pcbIUScale.mmToIU( 50 ), 0 },
                                  { pcbIUScale.mmToIU( 50 ), pcbIUScale.mmToIU( 40 ) },
                                  { 0, pcbIUScale.mmToIU( 40 ) } };

    for( int i = 0; i < 4; ++i )
    {
        PCB_SHAPE* edge = new PCB_SHAPE( &aBoard, SHAPE_T::SEGMENT );
        edge->SetLayer( Edge_Cuts );
        edge->SetStart( corners[i] );
        edge->SetEnd( corners[( i + 1 ) % 4] );
        aBoard.Add( edge );
    }
}


void addFootprintAndTrack( BOARD& aBoard )
{
    NETINFO_ITEM* net = new NETINFO_ITEM( &aBoard, wxS( "GND" ) );
    aBoard.Add( net );

    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetFPID( LIB_ID( wxS( "TestPoint" ), wxS( "Pad" ) ) );
    footprint->SetReference( wxS( "J1" ) );
    footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 10 ) ) );

    PAD* pad = new PAD( footprint );
    pad->SetNumber( wxS( "1" ) );
    pad->SetSize( ::PADSTACK::ALL_LAYERS, VECTOR2I( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 2 ) ) );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( PAD::SMDMask() );
    pad->SetPosition( footprint->GetPosition() );
    pad->SetNet( net );
    footprint->Add( pad );
    aBoard.Add( footprint );

    PCB_TRACK* track = new PCB_TRACK( &aBoard );
    track->SetStart( footprint->GetPosition() );
    track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 20 ), pcbIUScale.mmToIU( 10 ) ) );
    track->SetLayer( F_Cu );
    track->SetNet( net );
    aBoard.Add( track );
}


// Write every beginning of the file which lacks its last bracket, and require an error of each
void checkEveryCut( const std::string& aText, const std::string& aName,
                    const std::function<void( const wxString& )>& aRead )
{
    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "specctra_cut" ) );
    const std::string        path = ( directory.Path() / aName ).string();
    const size_t             last = aText.rfind( ')' );
    size_t                   accepted = 0;

    BOOST_REQUIRE( last != std::string::npos );

    for( size_t length = 0; length <= last; ++length )
    {
        std::ofstream( path, std::ios::binary | std::ios::trunc ) << aText.substr( 0, length );

        BOOST_TEST_CONTEXT( aName << " cut to " << length << " bytes" )
        {
            try
            {
                aRead( wxString::FromUTF8( path ) );
                ++accepted;
            }
            catch( const IO_ERROR& )
            {
            }
        }
    }

    BOOST_CHECK_MESSAGE( accepted == 0, aName << ": " << accepted << " cut files were accepted" );

    // The whole file is still read
    std::ofstream( path, std::ios::binary | std::ios::trunc ) << aText;
    BOOST_CHECK_NO_THROW( aRead( wxString::FromUTF8( path ) ) );
}

} // namespace


BOOST_AUTO_TEST_SUITE( SpecctraTruncated )


// A session cut off anywhere is refused, and takes nothing from the board
BOOST_AUTO_TEST_CASE( CutSessionIsRefused )
{
    LOCALE_IO toggle;
    BOARD     board;
    addFootprintAndTrack( board );

    TOOL_MANAGER toolMgr;
    toolMgr.SetEnvironment( &board, nullptr, nullptr, nullptr, nullptr );
    toolMgr.RegisterTool( new KI_TEST::DUMMY_TOOL() );

    const size_t tracks = board.Tracks().size();
    const int    width = static_cast<PCB_TRACK*>( board.Tracks().front() )->GetWidth();

    checkEveryCut( SESSION_TEXT, "cut.ses",
                   [&]( const wxString& aPath )
                   {
                       BOARD_COMMIT commit( &toolMgr, true, false );

                       try
                       {
                           ImportSpecctraSession( &board, aPath, commit );
                       }
                       catch( ... )
                       {
                           BOOST_REQUIRE( commit.Empty() );
                           BOOST_REQUIRE_EQUAL( board.Tracks().size(), tracks );
                           BOOST_REQUIRE_EQUAL( static_cast<PCB_TRACK*>( board.Tracks().front() )->GetWidth(), width );
                           throw;
                       }

                       commit.Revert();
                   } );
}


BOOST_AUTO_TEST_CASE( CutDesignIsRefused )
{
    LOCALE_IO toggle;
    BOARD     board;
    addOutline( board );
    addFootprintAndTrack( board );

    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "specctra_design" ) );
    const std::string        whole = ( directory.Path() / "whole.dsn" ).string();
    ExportBoardToSpecctraFile( &board, wxString::FromUTF8( whole ) );

    std::stringstream text;
    text << std::ifstream( whole, std::ios::binary ).rdbuf();
    BOOST_REQUIRE( !text.str().empty() );

    checkEveryCut( text.str(), "cut.dsn",
                   []( const wxString& aPath )
                   {
                       SPECCTRA_DB db;
                       db.LoadPCB( aPath );
                   } );
}


BOOST_AUTO_TEST_SUITE_END()

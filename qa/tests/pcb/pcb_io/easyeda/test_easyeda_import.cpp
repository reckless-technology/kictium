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

/**
 * @file test_easyeda_import.cpp
 * Test suite for import of EasyEDA standard-format boards.
 */

#include <pcb_utils/board_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/easyeda/pcb_io_easyeda_parser.h>
#include <pcb/pcb_io/pcb_io.h>
#include <pcb/pcb_io/pcb_io_mgr.h>

#include <board.h>
#include <board_design_settings.h>
#include <netclass.h>
#include <pcb_track.h>
#include <project/net_settings.h>

#include <fstream>


struct EASYEDA_IMPORT_FIXTURE
{
    EASYEDA_IMPORT_FIXTURE() {}
};


BOOST_FIXTURE_TEST_SUITE( EasyedaImport, EASYEDA_IMPORT_FIXTURE )


BOOST_AUTO_TEST_CASE( BoardLoadImportsDefaultClearance )
{
    wxString dataPath = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir()
                                            + "plugins/easyeda/PCB_PCB_ESP32-PICO-D4 smart watch_2023-09-02.json" );

    IO_RELEASER<PCB_IO> plugin( PCB_IO_MGR::FindPlugin( PCB_IO_MGR::EASYEDA ) );
    BOOST_REQUIRE( plugin );

    std::unique_ptr<BOARD> board( plugin->LoadBoard( dataPath, nullptr ) );
    BOOST_REQUIRE( board );

    std::shared_ptr<NETCLASS> defaultNetclass = board->GetDesignSettings().m_NetSettings->GetDefaultNetclass();

    BOOST_CHECK_EQUAL( defaultNetclass->GetClearance(), PCB_IO_EASYEDA_PARSER( nullptr ).ScaleSize( 0.6 ) );
    BOOST_CHECK( board->m_LegacyNetclassesLoaded );
}


// A board ending at Inner3 has five copper layers in EasyEDA.  A KiCad board holds an even number, so the
// file written from one with five could never be opened again
BOOST_AUTO_TEST_CASE( OddCopperLayerCountRoundsUpAndReloads )
{
    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "easyeda_odd_copper" ) );
    const std::string        path = ( directory.Path() / "odd.json" ).string();

    // Inner3 is listed ahead of Inner1, and one track lies on it
    std::ofstream( path ) << R"({"head":{"docType":"3","editorVersion":"6.5.34","x":"4000","y":"3000"},)"
                             R"("canvas":"CA~1000~1000~#000000~yes~#FFFFFF~10~1000~1000~line~0.5~mil~1~45~",)"
                             R"("shape":["TRACK~1~23~~4000 3000 4100 3000~gge1~0"],)"
                             R"("layers":["1~TopLayer~#FF0000~true~true~true~",)"
                             R"("2~BottomLayer~#0000FF~true~false~true~",)"
                             R"("23~Inner3~#66CC33~true~false~true~",)"
                             R"("21~Inner1~#999900~true~false~true~",)"
                             R"("22~Inner2~#999900~true~false~true~"],)"
                             R"("objects":[],"BBox":{"x":4000,"y":3000,"width":100,"height":100},)"
                             R"("preference":{},"DRCRULE":{},"netColors":{}})";

    IO_RELEASER<PCB_IO> plugin( PCB_IO_MGR::FindPlugin( PCB_IO_MGR::EASYEDA ) );
    BOOST_REQUIRE( plugin );

    std::unique_ptr<BOARD> board = plugin->LoadBoard( wxString::FromUTF8( path ), nullptr );
    BOOST_REQUIRE( board );
    BOOST_CHECK_EQUAL( board->GetCopperLayerCount(), 6 );
    BOOST_REQUIRE_EQUAL( board->Tracks().size(), 1 );
    BOOST_CHECK_EQUAL( board->Tracks().front()->GetLayer(), In3_Cu );

    const std::filesystem::path saved = directory.Path() / "odd.kicad_pcb";
    KI_TEST::DumpBoardToFile( *board, saved.string() );

    std::unique_ptr<BOARD> reloaded;
    BOOST_REQUIRE_NO_THROW( reloaded = KI_TEST::ReadBoardFromFileOrStream( saved.string() ) );
    BOOST_REQUIRE( reloaded );
    BOOST_CHECK_EQUAL( reloaded->GetCopperLayerCount(), 6 );
    BOOST_REQUIRE_EQUAL( reloaded->Tracks().size(), 1 );
    BOOST_CHECK_EQUAL( reloaded->Tracks().front()->GetLayer(), In3_Cu );
}


BOOST_AUTO_TEST_SUITE_END()

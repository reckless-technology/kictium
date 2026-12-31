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

#include <filesystem>

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/data/test_case.hpp>

#include <pcb_utils/board_test_utils.h>
#include <pcb_utils/board_file_utils.h>
#include <board.h>
#include <footprint.h>
#include <pcb_shape.h>
#include <fmt/format.h>
#include <qa_utils/file_utils.h>
#include <fstream>
#include <numeric>
#include <settings/settings_manager.h>


namespace
{
struct SAVE_LOAD_TEST_FIXTURE
{
    SAVE_LOAD_TEST_FIXTURE() {}

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
};

const std::vector<wxString> RegressionSaveLoadTests_tests = {
    "issue18",   "issue832",  "issue2568", "issue5313",        "issue5854",        "issue6260",
    "issue6945", "issue7267", "padstacks", "padstacks_normal", "padstacks_complex"
    /* "issue8003", */ // issue8003 is flaky on some platforms
};

}; // namespace


BOOST_DATA_TEST_CASE_F( SAVE_LOAD_TEST_FIXTURE, RegressionSaveLoadTests,
                        boost::unit_test::data::make( RegressionSaveLoadTests_tests ), relPath )
{
    const std::filesystem::path savePath = std::filesystem::temp_directory_path() / "group_saveload_tst.kicad_pcb";

    KI_TEST::LoadBoard( m_settingsManager, relPath, m_board );
    KI_TEST::DumpBoardToFile( *m_board.get(), savePath.string() );

    std::unique_ptr<BOARD> board2 = KI_TEST::ReadBoardFromFileOrStream( savePath.string() );
}


// A turned footprint's polygon is kept in its own coordinates.  Saving worked it back from the board's rounded points,
// which moved vertices by a nanometer with each save
BOOST_AUTO_TEST_CASE( TurnedFootprintPolygonDoesNotDriftWithSaving )
{
    KI_TEST::SCOPED_TEMP_DIR    dir( wxS( "qa_polygon_drift" ) );
    const std::filesystem::path authored = dir.Path() / "authored.kicad_pcb";
    const std::filesystem::path saved = dir.Path() / "saved.kicad_pcb";
    std::string                 points;

    // Coordinates with no short binary form, so that turning them must round
    for( int ii = 0; ii < 40; ++ii )
    {
        const double angle = ii * 2.0 * M_PI / 40;
        points += fmt::format( " (xy {:.6f} {:.6f})", 3.000001 * std::cos( angle ), 2.000003 * std::sin( angle ) );
    }

    std::ofstream( authored ) << "(kicad_pcb (version 20240108) (generator \"pcbnew\")\n"
                                 "  (layers (0 \"F.Cu\" signal) (31 \"B.Cu\" signal) (37 \"F.SilkS\" user))\n"
                                 "  (footprint \"turned\" (layer \"F.Cu\") (at 100.000007 80.000003 37)\n"
                                 "    (fp_poly (pts"
                              << points
                              << ") (stroke (width 0.1) (type solid)) (fill solid)"
                                 " (layer \"F.SilkS\"))\n"
                                 "  )\n)\n";

    auto libraryPoints = []( BOARD& aBoard ) -> std::vector<VECTOR2I>
    {
        BOOST_REQUIRE_EQUAL( aBoard.Footprints().size(), 1 );

        for( BOARD_ITEM* item : aBoard.Footprints().front()->GraphicalItems() )
        {
            if( PCB_SHAPE* shape = dynamic_cast<PCB_SHAPE*>( item ) )
                return shape->GetLibPoly().COutline( 0 ).CPoints();
        }

        BOOST_FAIL( "the footprint has no polygon" );
        return {};
    };

    std::unique_ptr<BOARD> board = KI_TEST::ReadBoardFromFileOrStream( authored.string() );
    BOOST_REQUIRE( board );

    const std::vector<VECTOR2I> original = libraryPoints( *board );

    for( int save = 1; save <= 3; ++save )
    {
        KI_TEST::DumpBoardToFile( *board, saved.string() );
        board = KI_TEST::ReadBoardFromFileOrStream( saved.string() );
        BOOST_REQUIRE( board );

        const std::vector<VECTOR2I> now = libraryPoints( *board );
        BOOST_REQUIRE_EQUAL( now.size(), original.size() );

        const size_t movedCount = std::inner_product( now.begin(), now.end(), original.begin(), size_t{ 0 },
                                                      std::plus<>(), std::not_equal_to<>() );

        BOOST_CHECK_MESSAGE( movedCount == 0, movedCount << " vertices had moved after save " << save );
    }
}

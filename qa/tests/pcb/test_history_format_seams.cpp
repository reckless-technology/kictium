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
 * @file
 * A board's file can be formatted in parts: the opening, each top-level item and the closing, one after another, give
 * the bytes the whole-board formatter gives.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <embedded_files.h>
#include <footprint.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <richio.h>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>


BOOST_AUTO_TEST_SUITE( PcbHistoryText )


namespace
{

/// The boards to compare: every .kicad_pcb under the demos and under the QA data
std::vector<std::filesystem::path> findBoards()
{
    const std::filesystem::path dataDir( KI_TEST::GetPcbnewTestDataDir() );
    const std::filesystem::path roots[] = { dataDir / ".." / ".." / ".." / "demos", dataDir / ".." };

    std::vector<std::filesystem::path> boards;

    for( const std::filesystem::path& root : roots )
    {
        std::error_code error;

        for( auto it = std::filesystem::recursive_directory_iterator( root, error );
             !error && it != std::filesystem::recursive_directory_iterator(); it.increment( error ) )
        {
            if( it->is_regular_file( error ) && it->path().extension() == ".kicad_pcb" )
                boards.push_back( std::filesystem::weakly_canonical( it->path() ) );
        }
    }

    std::sort( boards.begin(), boards.end() );
    boards.erase( std::unique( boards.begin(), boards.end() ), boards.end() );
    return boards;
}


std::string formatWhole( BOARD& aBoard )
{
    PCB_IO_KICAD_SEXPR writer;
    STRING_FORMATTER   formatter;

    writer.FormatBoardToFormatter( &formatter, &aBoard );
    return formatter.GetString();
}


/// The file as its parts: the opening, every item in file order, the closing
std::string formatInParts( BOARD& aBoard, size_t* aItemCount )
{
    PCB_IO_KICAD_SEXPR writer;
    std::string        joined;

    {
        STRING_FORMATTER formatter;
        writer.FormatBoardOpening( &formatter, &aBoard );
        joined += formatter.GetString();
    }

    const std::vector<const BOARD_ITEM*> items = PCB_IO_KICAD_SEXPR::GetBoardItemsInFileOrder( &aBoard );

    for( const BOARD_ITEM* item : items )
    {
        STRING_FORMATTER formatter;
        writer.FormatBoardItem( &formatter, item );
        joined += formatter.GetString();
    }

    {
        STRING_FORMATTER formatter;
        writer.FormatBoardClosing( &formatter, &aBoard );
        joined += formatter.GetString();
    }

    *aItemCount = items.size();
    return joined;
}

} // namespace


/**
 * The parts join to the whole, byte for byte, for every board the repository holds.  A board that does not load as a
 * current KiCad board file (the QA data keeps damaged and future-format files on purpose) is counted and skipped.
 */
BOOST_AUTO_TEST_CASE( JoinedPartsEqualTheWholeBoard )
{
    const std::vector<std::filesystem::path> boards = findBoards();

    BOOST_REQUIRE_GT( boards.size(), 100u );

    size_t identical = 0;
    size_t notLoadable = 0;
    size_t withEmbeddedFiles = 0;
    size_t withGroups = 0;
    size_t withGenerators = 0;
    size_t withConstraints = 0;
    size_t withZones = 0;
    size_t itemTotal = 0;
    size_t byteTotal = 0;

    for( const std::filesystem::path& path : boards )
    {
        std::unique_ptr<BOARD> board;

        try
        {
            board = KI_TEST::ReadBoardFromFileOrStream( path.string() );
        }
        catch( ... )
        {
        }

        if( !board )
        {
            ++notLoadable;
            continue;
        }

        const std::string whole = formatWhole( *board );

        size_t            itemCount = 0;
        const std::string joined = formatInParts( *board, &itemCount );

        BOOST_CHECK_MESSAGE( joined == whole, "The parts of " << path.string() << " (" << joined.size()
                                                              << " bytes) differ from the whole (" << whole.size()
                                                              << " bytes)" );

        // Every top-level item is in the list, once (markers are never saved)
        const size_t expectedCount = board->Footprints().size() + board->Drawings().size() + board->Tracks().size()
                                     + board->Points().size() + board->Zones().size() + board->Groups().size()
                                     + board->Generators().size() + board->Constraints().size();
        BOOST_CHECK_EQUAL( itemCount, expectedCount );

        // The whole path is repeatable, so a part is not compared with a changed board
        BOOST_CHECK_MESSAGE( formatWhole( *board ) == whole, "Formatting " << path.string() << " twice differs" );

        if( joined == whole )
            ++identical;

        itemTotal += itemCount;
        byteTotal += whole.size();

        if( !board->GetEmbeddedFiles()->EmbeddedFileMap().empty() )
            ++withEmbeddedFiles;

        if( !board->Groups().empty() )
            ++withGroups;

        if( !board->Generators().empty() )
            ++withGenerators;

        if( !board->Constraints().empty() )
            ++withConstraints;

        if( !board->Zones().empty() )
            ++withZones;
    }

    BOOST_TEST_MESSAGE(
            "boards found " << boards.size() << ", compared " << identical + ( boards.size() - identical - notLoadable )
                            << ", byte-identical " << identical << ", not loadable " << notLoadable << "; items "
                            << itemTotal << ", bytes " << byteTotal << "; boards with embedded files "
                            << withEmbeddedFiles << ", groups " << withGroups << ", generators " << withGenerators
                            << ", constraints " << withConstraints << ", zones " << withZones );

    BOOST_CHECK_GT( identical, 100u );
    BOOST_CHECK_GT( withZones, 0u );
}


BOOST_AUTO_TEST_SUITE_END()

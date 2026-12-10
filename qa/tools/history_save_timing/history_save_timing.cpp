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
 * Times what a local-history save does to a board, with no display.
 *
 * The save formats the whole board as a file and hands the text on to be prettified.  This tool measures that, and
 * measures the file as its parts: the opening, one text per top-level item in file order, and the closing.  The
 * parts joined must equal the whole text byte for byte; the tool exits non-zero if they do not.
 *
 * Every figure is the median of the timed repeats after one warm-up, with the smallest and largest in brackets, so
 * the spread is always printed.  The load average and the machine's processor are printed with it: a figure from a
 * loaded machine is a size, not a baseline.
 *
 *     qa_history_save_timing [--repeat N] board.kicad_pcb
 */

#include <algorithm>
#include <chrono>
#include <clocale>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <wx/cmdline.h>
#include <wx/filename.h>
#include <wx/init.h>

#include <board.h>
#include <footprint.h>
#include <io/kicad/kicad_io_utils.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_track.h>
#include <pcb_utils/board_file_utils.h>
#include <pgm_base.h>
#include <properties/property_mgr.h>
#include <richio.h>
#include <settings/settings_manager.h>
#include <string_utils.h>
#include <wildcards_and_files_ext.h>
#include <zone.h>


namespace
{

struct TIMING_PGM : public PGM_BASE
{
    void MacOpenFile( const wxString& aFileName [[maybe_unused]] ) override {}
};


TIMING_PGM g_program;


using CLOCK = std::chrono::steady_clock;


double millisecondsSince( CLOCK::time_point aStart )
{
    return std::chrono::duration<double, std::milli>( CLOCK::now() - aStart ).count();
}


double readOneMinuteLoad()
{
    std::ifstream in( "/proc/loadavg" );
    double        load = -1.0;

    if( in.is_open() )
        in >> load;

    return load;
}


std::string readProcessorName()
{
    std::ifstream in( "/proc/cpuinfo" );
    std::string   line;

    while( std::getline( in, line ) )
    {
        if( line.rfind( "model name", 0 ) == 0 )
        {
            const size_t colon = line.find( ':' );
            return colon == std::string::npos ? line : line.substr( colon + 2 );
        }
    }

    return "unknown";
}


/// The median, smallest and largest of a set of timed repeats
struct SPREAD
{
    double median = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
};


SPREAD spreadOf( std::vector<double> aValues )
{
    SPREAD spread;

    if( aValues.empty() )
        return spread;

    std::sort( aValues.begin(), aValues.end() );

    const size_t count = aValues.size();

    spread.median = ( count % 2 ) ? aValues[count / 2] : 0.5 * ( aValues[count / 2 - 1] + aValues[count / 2] );
    spread.minimum = aValues.front();
    spread.maximum = aValues.back();
    return spread;
}


void printRow( const char* aName, const SPREAD& aSpread, const char* aUnit = "ms" )
{
    std::printf( "  %-52s %10.3f %s  [%.3f to %.3f]\n", aName, aSpread.median, aUnit, aSpread.minimum,
                 aSpread.maximum );
}


/// The groups the per-item figures are given in
const char* kindOf( const BOARD_ITEM* aItem )
{
    switch( aItem->Type() )
    {
    case PCB_FOOTPRINT_T: return "footprint";
    case PCB_ZONE_T: return "zone";
    case PCB_TRACE_T:
    case PCB_ARC_T: return "track";
    case PCB_VIA_T: return "via";
    case PCB_GENERATOR_T: return "generator";
    case PCB_GROUP_T: return "group";
    default: return "drawing and other";
    }
}


std::unique_ptr<BOARD> loadBoard( const wxFileName& aBoardName, SETTINGS_MANAGER& aManager )
{
    wxFileName projectName( aBoardName );
    projectName.SetExt( FILEEXT::ProjectFileExtension );

    if( projectName.Exists() )
        aManager.LoadProject( projectName.GetFullPath() );

    std::unique_ptr<BOARD> board;

    try
    {
        board = KI_TEST::ReadBoardFromFileOrStream( std::string( aBoardName.GetFullPath().ToUTF8() ) );
    }
    catch( const IO_ERROR& ioe )
    {
        std::printf( "error loading board: %s\n", TO_UTF8( ioe.What() ) );
        return nullptr;
    }

    if( !board )
        return nullptr;

    if( projectName.Exists() )
        board->SetProject( &aManager.Prj() );

    board->BuildListOfNets();
    board->BuildConnectivity();

    return board;
}


/// What one timed pass over the file's parts measured
struct PARTS_PASS
{
    double              openingMilliseconds = 0.0;
    double              closingMilliseconds = 0.0;
    double              itemsMilliseconds = 0.0;
    double              joinMilliseconds = 0.0;
    std::vector<double> itemMilliseconds; ///< one per item, in file order
    std::vector<size_t> itemBytes;
    bool                isJoinIdentical = false;
};


PARTS_PASS timePartsPass( BOARD& aBoard, const std::vector<const BOARD_ITEM*>& aItems, const std::string& aWhole )
{
    PARTS_PASS pass;

    PCB_IO_KICAD_SEXPR writer;

    std::string opening;
    std::string closing;

    {
        STRING_FORMATTER formatter;
        const auto       start = CLOCK::now();
        writer.FormatBoardOpening( &formatter, &aBoard );
        pass.openingMilliseconds = millisecondsSince( start );
        opening = formatter.GetString();
    }

    std::vector<std::string> texts( aItems.size() );

    pass.itemMilliseconds.resize( aItems.size() );
    pass.itemBytes.resize( aItems.size() );

    const auto itemsStart = CLOCK::now();

    for( size_t index = 0; index < aItems.size(); ++index )
    {
        STRING_FORMATTER formatter;
        const auto       start = CLOCK::now();
        writer.FormatBoardItem( &formatter, aItems[index] );
        pass.itemMilliseconds[index] = millisecondsSince( start );
        texts[index] = std::move( formatter.MutableString() );
        pass.itemBytes[index] = texts[index].size();
    }

    pass.itemsMilliseconds = millisecondsSince( itemsStart );

    {
        STRING_FORMATTER formatter;
        const auto       start = CLOCK::now();
        writer.FormatBoardClosing( &formatter, &aBoard );
        pass.closingMilliseconds = millisecondsSince( start );
        closing = formatter.GetString();
    }

    const auto joinStart = CLOCK::now();

    std::string joined;
    joined.reserve( aWhole.size() );
    joined += opening;

    for( const std::string& text : texts )
        joined += text;

    joined += closing;
    pass.joinMilliseconds = millisecondsSince( joinStart );

    pass.isJoinIdentical = joined == aWhole;
    return pass;
}

} // namespace


int main( int argc, char** argv )
{
    wxInitialize( argc, argv );
    std::setlocale( LC_ALL, "C" );
    std::setvbuf( stdout, nullptr, _IOLBF, 0 );

    SetPgm( &g_program );
    Pgm().InitPgm( true, true );
    PROPERTY_MANAGER::Instance().Rebuild();

    static const wxCmdLineEntryDesc commandLine[] = {
        { wxCMD_LINE_OPTION, nullptr, "repeat", "timed repeats after one warm-up (default 7)", wxCMD_LINE_VAL_NUMBER,
          wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_PARAM, nullptr, nullptr, "board.kicad_pcb", wxCMD_LINE_VAL_STRING, 0 },
        { wxCMD_LINE_NONE, nullptr, nullptr, nullptr, wxCMD_LINE_VAL_NONE, 0 }
    };

    wxCmdLineParser parser( argc, argv );
    parser.SetDesc( commandLine );

    auto finish = [&]( int aCode )
    {
        Pgm().Destroy();
        wxUninitialize();
        return aCode;
    };

    if( parser.Parse() != 0 )
        return finish( 1 );

    long repeat = 7;
    parser.Found( "repeat", &repeat );
    repeat = std::max( 1L, repeat );

    wxFileName boardName( parser.GetParam( 0 ) );
    boardName.MakeAbsolute();

    const std::time_t now = std::time( nullptr );
    char              date[32];
    std::strftime( date, sizeof( date ), "%Y-%m-%d", std::localtime( &now ) );

    std::printf( "history save timing, %s\n", date );
    std::printf( "machine: %s, %u hardware threads; one-minute load at the start %.2f\n", readProcessorName().c_str(),
                 std::thread::hardware_concurrency(), readOneMinuteLoad() );
    std::printf( "board: %s; one warm-up, then %ld timed repeats; figures are the median [smallest to largest]\n",
                 TO_UTF8( boardName.GetFullName() ), repeat );

    std::unique_ptr<BOARD> board = loadBoard( boardName, Pgm().GetSettingsManager() );

    if( !board )
        return finish( 1 );

    std::printf( "footprints %zu, tracks and vias %zu, zones %zu, generators %zu, drawings %zu, groups %zu\n\n",
                 board->Footprints().size(), board->Tracks().size(), board->Zones().size(), board->Generators().size(),
                 board->Drawings().size(), board->Groups().size() );

    // A: the whole board, as the history saver does it
    std::string         whole;
    std::vector<double> wholeMilliseconds;

    // B: the prettify pass that the pool thread runs on that text
    std::vector<double> prettifyMilliseconds;
    size_t              prettifiedBytes = 0;

    // C: the sort that gives the file order
    std::vector<double>            orderMilliseconds;
    std::vector<const BOARD_ITEM*> items;

    // D and E: the parts
    std::vector<PARTS_PASS> passes;
    bool                    isEveryJoinIdentical = true;

    for( long run = 0; run <= repeat; ++run ) // run 0 is the warm-up
    {
        const bool isWarmUp = run == 0;

        {
            PCB_IO_KICAD_SEXPR writer;
            STRING_FORMATTER   formatter;
            const auto         start = CLOCK::now();
            writer.FormatBoardToFormatter( &formatter, board.get() );
            const double milliseconds = millisecondsSince( start );

            if( !isWarmUp )
                wholeMilliseconds.push_back( milliseconds );

            whole = std::move( formatter.MutableString() );
        }

        {
            std::string text = whole;
            const auto  start = CLOCK::now();
            KICAD_FORMAT::Prettify( text, KICAD_FORMAT::FORMAT_MODE::NORMAL );
            const double milliseconds = millisecondsSince( start );

            if( !isWarmUp )
                prettifyMilliseconds.push_back( milliseconds );

            prettifiedBytes = text.size();
        }

        {
            const auto start = CLOCK::now();
            items = PCB_IO_KICAD_SEXPR::GetBoardItemsInFileOrder( board.get() );
            const double milliseconds = millisecondsSince( start );

            if( !isWarmUp )
                orderMilliseconds.push_back( milliseconds );
        }

        PARTS_PASS pass = timePartsPass( *board, items, whole );

        isEveryJoinIdentical = isEveryJoinIdentical && pass.isJoinIdentical;

        if( !isWarmUp )
            passes.push_back( std::move( pass ) );
    }

    std::printf( "the whole file\n" );
    std::printf( "  text %zu bytes, after prettify %zu bytes\n", whole.size(), prettifiedBytes );
    printRow( "A  format the whole board", spreadOf( wholeMilliseconds ) );
    printRow( "B  prettify that text (done on the pool thread)", spreadOf( prettifyMilliseconds ) );
    printRow( "C  build the file order (the sorted sets)", spreadOf( orderMilliseconds ) );

    std::vector<double> openingMilliseconds;
    std::vector<double> closingMilliseconds;
    std::vector<double> itemsMilliseconds;
    std::vector<double> joinMilliseconds;

    for( const PARTS_PASS& pass : passes )
    {
        openingMilliseconds.push_back( pass.openingMilliseconds );
        closingMilliseconds.push_back( pass.closingMilliseconds );
        itemsMilliseconds.push_back( pass.itemsMilliseconds );
        joinMilliseconds.push_back( pass.joinMilliseconds );
    }

    std::printf( "\nthe file as parts, %zu top-level items\n", items.size() );
    printRow( "D  the opening", spreadOf( openingMilliseconds ) );
    printRow( "D  every item, one after another", spreadOf( itemsMilliseconds ) );
    printRow( "D  the closing", spreadOf( closingMilliseconds ) );
    printRow( "E  join the parts into one string", spreadOf( joinMilliseconds ) );

    // Per item, the median over the repeats, so one slow repeat does not make an item look large
    std::vector<double> itemMedian( items.size() );

    for( size_t index = 0; index < items.size(); ++index )
    {
        std::vector<double> samples;

        for( const PARTS_PASS& pass : passes )
            samples.push_back( pass.itemMilliseconds[index] );

        itemMedian[index] = spreadOf( samples ).median;
    }

    struct KIND_FIGURES
    {
        size_t              count = 0;
        size_t              bytes = 0;
        double              milliseconds = 0.0;
        size_t              overFour = 0;
        size_t              overSixteen = 0;
        std::vector<double> times;
    };

    std::map<std::string, KIND_FIGURES> kinds;

    for( size_t index = 0; index < items.size(); ++index )
    {
        KIND_FIGURES& figures = kinds[kindOf( items[index] )];

        ++figures.count;
        figures.bytes += passes.front().itemBytes[index];
        figures.milliseconds += itemMedian[index];
        figures.times.push_back( itemMedian[index] );

        if( itemMedian[index] > 4.0 )
            ++figures.overFour;

        if( itemMedian[index] > 16.7 )
            ++figures.overSixteen;
    }

    std::printf( "\nper kind of item (each item's time is its median over the repeats)\n" );
    std::printf( "  %-20s %8s %12s %10s %12s %8s %8s\n", "kind", "items", "bytes", "total ms", "median ms", "> 4 ms",
                 "> 16.7 ms" );

    for( auto& [name, figures] : kinds )
    {
        std::printf( "  %-20s %8zu %12zu %10.2f %12.4f %8zu %8zu\n", name.c_str(), figures.count, figures.bytes,
                     figures.milliseconds, spreadOf( figures.times ).median, figures.overFour, figures.overSixteen );
    }

    std::vector<size_t> order( items.size() );

    for( size_t index = 0; index < order.size(); ++index )
        order[index] = index;

    std::sort( order.begin(), order.end(),
               [&]( size_t aFirst, size_t aSecond )
               {
                   return itemMedian[aFirst] > itemMedian[aSecond];
               } );

    std::printf( "\nthe five slowest items (median over the repeats; smallest to largest repeat)\n" );

    for( size_t rank = 0; rank < std::min<size_t>( 5, order.size() ); ++rank )
    {
        const size_t        index = order[rank];
        std::vector<double> samples;

        for( const PARTS_PASS& pass : passes )
            samples.push_back( pass.itemMilliseconds[index] );

        const SPREAD      spread = spreadOf( samples );
        const BOARD_ITEM* item = items[index];
        size_t            detail = 0;
        const char*       detailName = "";

        if( item->Type() == PCB_FOOTPRINT_T )
        {
            detail = static_cast<const FOOTPRINT*>( item )->Pads().size();
            detailName = "pads";
        }
        else if( item->Type() == PCB_ZONE_T )
        {
            detail = static_cast<const ZONE*>( item )->GetLayerSet().count();
            detailName = "layers";
        }

        std::printf( "  %-10s %8zu bytes %8.3f ms [%.3f to %.3f]  %zu %s\n", kindOf( item ),
                     passes.front().itemBytes[index], spread.median, spread.minimum, spread.maximum, detail,
                     detailName );
    }

    std::printf( "\nthe parts joined %s the whole text, byte for byte, in every one of %zu passes\n",
                 isEveryJoinIdentical ? "equal" : "DO NOT EQUAL", passes.size() + 1 );
    std::printf( "one-minute load at the end %.2f\n", readOneMinuteLoad() );

    return finish( isEveryJoinIdentical ? 0 : 2 );
}

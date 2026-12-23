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
 * It then times BOARD_HISTORY_TEXT, the text kept between saves: the first catching up of a session, and the
 * catching up after one track moved, one small footprint moved and the footprint with the most pads moved, each in
 * slices of the 4 ms budget, with the longest single slice, the check a modification runs and the snapshot.  Each
 * kept text must equal a whole format of the board at that moment, or the tool exits non-zero.
 *
 * It also times the zone fills: copying every zone's fill outlines (what the interface thread does for a dirty zone),
 * and formatting the largest zone's fills from the copy (what the pool thread does); the footprints, whole and by their
 * largest single part, against their count of children, for each threshold of footprints in parts; the first edit of a
 * session with the fills and footprints formatted in each of the cache's ways, taken in turn; and the footprint with
 * the most pads moved, formatted whole and in parts in turn.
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
#include <cstdint>
#include <ctime>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <wx/cmdline.h>
#include <wx/filename.h>
#include <wx/init.h>

#include <board.h>
#include <board_commit.h>
#include <board_history_text.h>
#include <footprint.h>
#include <io/kicad/kicad_io_utils.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_track.h>
#include <pcb_utils/board_file_utils.h>
#include <pcbnew_settings.h>
#include <pgm_base.h>
#include <properties/property_mgr.h>
#include <richio.h>
#include <settings/settings_manager.h>
#include <string_utils.h>
#include <tool/tool_manager.h>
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


/// One catching up of the kept text, sliced as the editor slices it
struct CATCH_UP
{
    size_t              slices = 0;
    double              totalMilliseconds = 0.0;
    double              longestMilliseconds = 0.0;
    std::vector<double> sliceMilliseconds;
};


const std::chrono::microseconds SLICE_BUDGET( 4000 );


CATCH_UP catchUpInSlices( BOARD_HISTORY_TEXT& aText )
{
    CATCH_UP catchUp;

    while( !aText.IsCaughtUp() )
    {
        const auto start = CLOCK::now();
        aText.CatchUp( SLICE_BUDGET );
        const double milliseconds = millisecondsSince( start );

        ++catchUp.slices;
        catchUp.sliceMilliseconds.push_back( milliseconds );
        catchUp.totalMilliseconds += milliseconds;
        catchUp.longestMilliseconds = std::max( catchUp.longestMilliseconds, milliseconds );
    }

    return catchUp;
}


std::string formatWhole( BOARD& aBoard )
{
    PCB_IO_KICAD_SEXPR writer;
    STRING_FORMATTER   formatter;

    writer.FormatBoardToFormatter( &formatter, &aBoard );
    return std::move( formatter.MutableString() );
}


/// The figures of one kind of edit over the repeats
struct EDIT_FIGURES
{
    std::vector<double> modification; ///< the cache's check at the editor's OnModify
    std::vector<double> catchUp;
    std::vector<double> longestSlice;
    std::vector<double> slices;
    std::vector<double> snapshot;
    std::vector<double> join;
};


void printEditFigures( const char* aName, const EDIT_FIGURES& aFigures )
{
    std::printf( "  %s\n", aName );
    printRow( "    the check at the modification", spreadOf( aFigures.modification ) );
    printRow( "    catching up, all slices", spreadOf( aFigures.catchUp ) );
    printRow( "    the longest single slice", spreadOf( aFigures.longestSlice ) );
    printRow( "    slices", spreadOf( aFigures.slices ), "  " );
    printRow( "    the snapshot (opening, pieces, closing)", spreadOf( aFigures.snapshot ) );
    printRow( "    joining the snapshot (done on the pool thread)", spreadOf( aFigures.join ) );
}


/// How the kept text formats what is large: the zone fills and the footprints with many children
struct CACHE_MODE
{
    const char* name;
    bool        isDeferringZoneFills;
    size_t      footprintPartsThreshold;
};


const CACHE_MODE CACHE_MODES[] = {
    { "fills and footprints whole in the slice (the cache as first built)", false, SIZE_MAX },
    { "fills deferred, footprints whole (before footprints in parts)", true, SIZE_MAX },
    { "fills deferred, large footprints in parts (now)", true, BOARD_HISTORY_TEXT::DEFAULT_FOOTPRINT_PARTS_THRESHOLD },
};


/**
 * The first edit of a session on a fresh cache, @a aRepeat times (after one warm-up) in each of #CACHE_MODES, the modes
 * taken in turn within each repeat, so the figures of each mode are taken close in time to the others'.  Each
 * catching up is sliced as the editor slices it.  Returns false if a kept text differs from the whole format.
 */
bool timeFirstEditCatchUp( BOARD& aBoard, long aRepeat )
{
    struct MODE_FIGURES
    {
        std::vector<double> longestSlice;
        std::vector<double> secondLongestSlice;
        std::vector<double> catchUp;
        std::vector<double> slices;
        std::vector<double> snapshot;
        std::vector<double> join;
    };

    constexpr size_t  modeCount = std::size( CACHE_MODES );
    MODE_FIGURES      figuresOf[modeCount];
    bool              isEveryTextIdentical = true;
    const std::string whole = formatWhole( aBoard );

    std::printf( "\nthe first edit of a session, in each way of formatting the large items, in turn\n" );

    for( long run = 0; run <= aRepeat; ++run )
    {
        for( size_t mode = 0; mode < modeCount; ++mode )
        {
            BOARD_HISTORY_TEXT text( aBoard );
            text.SetDefersZoneFills( CACHE_MODES[mode].isDeferringZoneFills );
            text.SetFootprintPartsThreshold( CACHE_MODES[mode].footprintPartsThreshold );
            text.OnBoardModified();

            const CATCH_UP catchUp = catchUpInSlices( text );

            auto                                        start = CLOCK::now();
            std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> snapshot = text.TakeSnapshot();
            const double                                snapshotMilliseconds = millisecondsSince( start );

            if( !snapshot )
            {
                std::printf( "  no snapshot after the first catching up\n" );
                return false;
            }

            start = CLOCK::now();
            const std::string joined = snapshot->Join();
            const double      joinMilliseconds = millisecondsSince( start );

            isEveryTextIdentical = isEveryTextIdentical && joined == whole;

            if( run == 0 )
                continue;

            std::vector<double> longest = catchUp.sliceMilliseconds;
            std::sort( longest.begin(), longest.end(), std::greater<double>() );

            MODE_FIGURES& figures = figuresOf[mode];
            figures.longestSlice.push_back( catchUp.longestMilliseconds );
            figures.secondLongestSlice.push_back( longest.size() > 1 ? longest[1] : 0.0 );
            figures.catchUp.push_back( catchUp.totalMilliseconds );
            figures.slices.push_back( static_cast<double>( catchUp.slices ) );
            figures.snapshot.push_back( snapshotMilliseconds );
            figures.join.push_back( joinMilliseconds );
        }
    }

    for( size_t mode = 0; mode < modeCount; ++mode )
    {
        const MODE_FIGURES& figures = figuresOf[mode];

        std::printf( "  %s\n", CACHE_MODES[mode].name );
        printRow( "    the longest single slice", spreadOf( figures.longestSlice ) );
        printRow( "    the second longest slice", spreadOf( figures.secondLongestSlice ) );
        printRow( "    catching up, all slices", spreadOf( figures.catchUp ) );
        printRow( "    slices", spreadOf( figures.slices ), "  " );
        printRow( "    the snapshot", spreadOf( figures.snapshot ) );
        printRow( "    joining the snapshot (done on the pool thread)", spreadOf( figures.join ) );
    }

    std::printf( "  every joined text %s the whole format\n", isEveryTextIdentical ? "equals" : "DOES NOT EQUAL" );
    return isEveryTextIdentical;
}


/**
 * What a footprint costs to format, whole and by its largest single part, against how many children it has: the
 * figures that choose the threshold above which a footprint is formatted in parts.  Each footprint's figure is its
 * median over @a aRepeat repeats after one warm-up.  Returns false if a footprint's parts differ from its text whole.
 */
bool timeFootprints( BOARD& aBoard, long aRepeat )
{
    std::printf( "\nthe footprints, whole and in parts\n" );

    PCB_IO_KICAD_SEXPR writer;
    STRING_FORMATTER   boardOpening;
    writer.FormatBoardOpening( &boardOpening, &aBoard );

    struct FOOTPRINT_FIGURES
    {
        const FOOTPRINT*    footprint = nullptr;
        size_t              children = 0;
        size_t              bytes = 0;
        std::vector<double> whole;       ///< one per repeat
        std::vector<double> largestPart; ///< one per repeat: its opening, a child or its closing
    };

    std::vector<FOOTPRINT_FIGURES> figures;
    bool                           isEveryFootprintIdentical = true;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        FOOTPRINT_FIGURES entry;
        entry.footprint = footprint;
        entry.children = PCB_IO_KICAD_SEXPR::GetFootprintChildrenInFileOrder( footprint ).size();
        figures.push_back( entry );
    }

    for( long run = 0; run <= aRepeat; ++run )
    {
        for( FOOTPRINT_FIGURES& entry : figures )
        {
            STRING_FORMATTER whole;
            auto             start = CLOCK::now();
            writer.FormatBoardItem( &whole, entry.footprint );
            const double wholeMilliseconds = millisecondsSince( start );

            STRING_FORMATTER parts;
            double           largestPart = 0.0;

            start = CLOCK::now();
            writer.FormatFootprintOpening( &parts, entry.footprint );
            largestPart = std::max( largestPart, millisecondsSince( start ) );

            for( const BOARD_ITEM* child : PCB_IO_KICAD_SEXPR::GetFootprintChildrenInFileOrder( entry.footprint ) )
            {
                start = CLOCK::now();
                writer.FormatFootprintChild( &parts, child );
                largestPart = std::max( largestPart, millisecondsSince( start ) );
            }

            start = CLOCK::now();
            writer.FormatFootprintClosing( &parts, entry.footprint );
            largestPart = std::max( largestPart, millisecondsSince( start ) );

            isEveryFootprintIdentical = isEveryFootprintIdentical && parts.GetString() == whole.GetString();
            entry.bytes = whole.GetString().size();

            if( run == 0 ) // the warm-up
                continue;

            entry.whole.push_back( wholeMilliseconds );
            entry.largestPart.push_back( largestPart );
        }
    }

    std::sort( figures.begin(), figures.end(),
               []( const FOOTPRINT_FIGURES& aFirst, const FOOTPRINT_FIGURES& aSecond )
               {
                   return aFirst.children > aSecond.children;
               } );

    std::printf( "  the ten with the most children (median over the repeats)\n" );
    std::printf( "    %-12s %8s %10s %10s %14s\n", "reference", "children", "bytes", "whole ms", "largest part ms" );

    for( size_t rank = 0; rank < std::min<size_t>( 10, figures.size() ); ++rank )
    {
        const FOOTPRINT_FIGURES& entry = figures[rank];
        std::printf( "    %-12s %8zu %10zu %10.3f %14.3f\n", TO_UTF8( entry.footprint->GetReference() ), entry.children,
                     entry.bytes, spreadOf( entry.whole ).median, spreadOf( entry.largestPart ).median );
    }

    // For each candidate threshold: the slowest footprint formatted whole (fewer children), how many go in parts, and
    // the largest single part of those, which is what a slice may overrun its budget by
    std::printf( "  by threshold: footprints with fewer children are whole, the others in parts\n" );
    std::printf( "    %-10s %18s %14s %18s\n", "threshold", "slowest whole ms", "in parts", "largest part ms" );

    for( size_t threshold : { 8, 16, 24, 32, 48, 64, 128, 256 } )
    {
        double slowestWhole = 0.0;
        double largestPart = 0.0;
        size_t inParts = 0;

        for( const FOOTPRINT_FIGURES& entry : figures )
        {
            if( entry.children < threshold )
            {
                slowestWhole = std::max( slowestWhole, spreadOf( entry.whole ).median );
            }
            else
            {
                ++inParts;
                largestPart = std::max( largestPart, spreadOf( entry.largestPart ).median );
            }
        }

        std::printf( "    %-10zu %18.3f %14zu %18.3f\n", threshold, slowestWhole, inParts, largestPart );
    }

    std::printf( "  every footprint's parts %s its text whole\n",
                 isEveryFootprintIdentical ? "equal" : "DO NOT EQUAL" );
    return isEveryFootprintIdentical;
}


/**
 * The footprint with the most pads moved, @a aRepeat times after one warm-up, on one cache, formatted whole and in
 * parts in turn: how long each catching up's slices are.  Returns false if a kept text differs from the whole format.
 */
bool timeLargeFootprintMove( BOARD& aBoard, long aRepeat, FOOTPRINT* aFootprint )
{
    TOOL_MANAGER toolManager;
    toolManager.SetEnvironment( &aBoard, nullptr, nullptr, nullptr, nullptr );

    BOARD_HISTORY_TEXT text( aBoard );
    bool               isEveryTextIdentical = true;

    text.OnBoardModified();
    text.CatchUpFully();

    std::printf( "\n%s (%zu children) moved, formatted whole and in parts in turn\n",
                 TO_UTF8( aFootprint->GetReference() ),
                 PCB_IO_KICAD_SEXPR::GetFootprintChildrenInFileOrder( aFootprint ).size() );

    struct MODE_FIGURES
    {
        std::vector<double> longestSlice;
        std::vector<double> catchUp;
        std::vector<double> slices;
    };

    MODE_FIGURES figuresOf[2];
    int          move = 0;

    for( long run = 0; run <= aRepeat; ++run )
    {
        for( int mode = 0; mode < 2; ++mode )
        {
            const bool isInParts = mode == 1;
            const int  step = ( move++ % 2 ) ? -pcbIUScale.mmToIU( 0.1 ) : pcbIUScale.mmToIU( 0.1 );

            text.SetFootprintPartsThreshold( isInParts ? BOARD_HISTORY_TEXT::DEFAULT_FOOTPRINT_PARTS_THRESHOLD
                                                       : SIZE_MAX );

            BOARD_COMMIT commit( &toolManager, true, false );
            commit.Modify( aFootprint );
            aFootprint->Move( VECTOR2I( step, step ) );
            commit.Push( wxT( "Move" ), SKIP_UNDO | SKIP_TEARDROPS );
            text.OnBoardModified();

            const CATCH_UP catchUp = catchUpInSlices( text );

            if( run == aRepeat )
            {
                std::optional<std::string> kept = text.GetText();
                isEveryTextIdentical = isEveryTextIdentical && kept && *kept == formatWhole( aBoard );
            }

            if( run == 0 ) // the warm-up
                continue;

            figuresOf[mode].longestSlice.push_back( catchUp.longestMilliseconds );
            figuresOf[mode].catchUp.push_back( catchUp.totalMilliseconds );
            figuresOf[mode].slices.push_back( static_cast<double>( catchUp.slices ) );
        }
    }

    for( int mode = 0; mode < 2; ++mode )
    {
        std::printf( "  %s\n", mode == 1 ? "in parts (now)" : "whole (before)" );
        printRow( "    the longest single slice", spreadOf( figuresOf[mode].longestSlice ) );
        printRow( "    catching up, all slices", spreadOf( figuresOf[mode].catchUp ) );
        printRow( "    slices", spreadOf( figuresOf[mode].slices ), "  " );
    }

    std::printf( "  restarts of a footprint in parts: %llu; the kept text %s the whole format\n",
                 static_cast<unsigned long long>( text.GetCounters().m_footprintRestarts ),
                 isEveryTextIdentical ? "equals" : "DOES NOT EQUAL" );
    return isEveryTextIdentical;
}


/**
 * What deferring the zone fills costs and saves: copying every zone's fill outlines (the interface thread's part),
 * and formatting the largest zone's fills from the copy (the pool thread's part).  Returns false if the zone's text in
 * three parts differs from its text whole.
 */
bool timeZoneFills( BOARD& aBoard, long aRepeat )
{
    std::printf( "\nthe zone fills\n" );

    PCB_IO_KICAD_SEXPR writer;
    STRING_FORMATTER   boardOpening;
    writer.FormatBoardOpening( &boardOpening, &aBoard );

    size_t      fillOutlines = 0;
    size_t      fillPoints = 0;
    size_t      fillBytes = 0;
    const ZONE* largest = nullptr;
    size_t      largestBytes = 0;
    bool        isEveryZoneIdentical = true;

    for( const ZONE* zone : aBoard.Zones() )
    {
        PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES fills = PCB_IO_KICAD_SEXPR::CopyZoneFills( zone );

        STRING_FORMATTER fillText;
        PCB_IO_KICAD_SEXPR::FormatZoneFills( &fillText, fills );

        STRING_FORMATTER opening;
        STRING_FORMATTER closing;
        STRING_FORMATTER whole;
        writer.FormatZoneOpening( &opening, zone );
        writer.FormatZoneClosing( &closing, zone );
        writer.FormatBoardItem( &whole, zone );

        isEveryZoneIdentical = isEveryZoneIdentical
                               && opening.GetString() + fillText.GetString() + closing.GetString() == whole.GetString();

        fillOutlines += fills.size();
        fillBytes += fillText.GetString().size();

        for( const PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINE& fill : fills )
            fillPoints += static_cast<size_t>( fill.m_outline.PointCount() );

        if( fillText.GetString().size() > largestBytes )
        {
            largestBytes = fillText.GetString().size();
            largest = zone;
        }
    }

    std::printf(
            "  %zu zones, %zu fill outlines, %zu points, %zu bytes of fill text; the largest zone's fills %zu bytes\n",
            aBoard.Zones().size(), fillOutlines, fillPoints, fillBytes, largestBytes );

    std::vector<double> copyAll;
    std::vector<double> copyLargest;
    std::vector<double> formatLargest;
    std::vector<double> formatAll;
    std::vector<double> openingAndClosingLargest;

    for( long run = 0; run <= aRepeat; ++run )
    {
        auto                                                start = CLOCK::now();
        std::vector<PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES> copies;
        copies.reserve( aBoard.Zones().size() );

        for( const ZONE* zone : aBoard.Zones() )
            copies.push_back( PCB_IO_KICAD_SEXPR::CopyZoneFills( zone ) );

        const double copyAllMilliseconds = millisecondsSince( start );

        double largestCopyMilliseconds = 0.0;
        double largestFormatMilliseconds = 0.0;
        double openingAndClosingMilliseconds = 0.0;

        if( largest )
        {
            start = CLOCK::now();
            PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES copy = PCB_IO_KICAD_SEXPR::CopyZoneFills( largest );
            largestCopyMilliseconds = millisecondsSince( start );

            STRING_FORMATTER text;
            start = CLOCK::now();
            PCB_IO_KICAD_SEXPR::FormatZoneFills( &text, copy );
            largestFormatMilliseconds = millisecondsSince( start );

            STRING_FORMATTER opening;
            STRING_FORMATTER closing;
            start = CLOCK::now();
            writer.FormatZoneOpening( &opening, largest );
            writer.FormatZoneClosing( &closing, largest );
            openingAndClosingMilliseconds = millisecondsSince( start );
        }

        start = CLOCK::now();

        for( const PCB_IO_KICAD_SEXPR::ZONE_FILL_OUTLINES& copy : copies )
        {
            STRING_FORMATTER text;
            PCB_IO_KICAD_SEXPR::FormatZoneFills( &text, copy );
        }

        const double formatAllMilliseconds = millisecondsSince( start );

        if( run == 0 ) // the warm-up
            continue;

        copyAll.push_back( copyAllMilliseconds );
        copyLargest.push_back( largestCopyMilliseconds );
        formatLargest.push_back( largestFormatMilliseconds );
        formatAll.push_back( formatAllMilliseconds );
        openingAndClosingLargest.push_back( openingAndClosingMilliseconds );
    }

    printRow( "  copy every zone's fills (interface thread)", spreadOf( copyAll ) );
    printRow( "  copy the largest zone's fills (interface thread)", spreadOf( copyLargest ) );
    printRow( "  the largest zone's opening and closing (interface)", spreadOf( openingAndClosingLargest ) );
    printRow( "  format the largest zone's fills (pool thread)", spreadOf( formatLargest ) );
    printRow( "  format every zone's fills (pool thread)", spreadOf( formatAll ) );
    std::printf( "  every zone's text in three parts %s its text whole\n",
                 isEveryZoneIdentical ? "equals" : "DOES NOT EQUAL" );
    return isEveryZoneIdentical;
}


/**
 * Time the kept text: its first catching up, then @a aRepeat moves (after one warm-up) of each item given, each
 * moved there and back in turn.  Returns false if a kept text differs from the whole format.
 */
bool timeKeptText( BOARD& aBoard, long aRepeat, const std::vector<std::pair<const char*, BOARD_ITEM*>>& aItems )
{
    TOOL_MANAGER toolManager;
    toolManager.SetEnvironment( &aBoard, nullptr, nullptr, nullptr, nullptr );

    BOARD_HISTORY_TEXT text( aBoard );
    bool               isEveryTextIdentical = true;

    auto checkIdentity = [&]( const std::string& aKept, const char* aContext )
    {
        const bool isIdentical = aKept == formatWhole( aBoard );

        if( !isIdentical )
            std::printf( "  the kept text DOES NOT EQUAL the whole format %s\n", aContext );

        isEveryTextIdentical = isEveryTextIdentical && isIdentical;
    };

    std::printf( "\nthe kept text (BOARD_HISTORY_TEXT), slices of %lld ms\n",
                 static_cast<long long>( SLICE_BUDGET.count() / 1000 ) );

    // The first edit of a session starts the cache: every item is formatted, in slices
    {
        const auto start = CLOCK::now();
        text.OnBoardModified();
        const double startMilliseconds = millisecondsSince( start );

        const CATCH_UP catchUp = catchUpInSlices( text );

        std::printf( "  the first edit of a session: start %.3f ms; %zu slices, %.1f ms in all, the longest %.3f ms "
                     "(one run)\n",
                     startMilliseconds, catchUp.slices, catchUp.totalMilliseconds, catchUp.longestMilliseconds );

        std::vector<double> longest = catchUp.sliceMilliseconds;
        std::sort( longest.begin(), longest.end(), std::greater<double>() );
        longest.resize( std::min<size_t>( 5, longest.size() ) );

        std::printf( "  its first slice, which lists the board's items, %.3f ms; the five longest slices",
                     catchUp.sliceMilliseconds.empty() ? 0.0 : catchUp.sliceMilliseconds.front() );

        for( double milliseconds : longest )
            std::printf( " %.3f", milliseconds );

        std::printf( " ms\n" );

        std::optional<std::string> kept = text.GetText();

        if( !kept )
        {
            std::printf( "  no snapshot after the first catching up\n" );
            return false;
        }

        checkIdentity( *kept, "after the first catching up" );
    }

    for( const auto& [name, item] : aItems )
    {
        EDIT_FIGURES figures;
        std::string  lastText;

        for( long run = 0; run <= aRepeat; ++run )
        {
            const int step = ( run % 2 ) ? -pcbIUScale.mmToIU( 0.1 ) : pcbIUScale.mmToIU( 0.1 );

            BOARD_COMMIT commit( &toolManager, true, false );
            commit.Modify( item );
            item->Move( VECTOR2I( step, step ) );
            commit.Push( wxT( "Move" ), SKIP_UNDO | SKIP_TEARDROPS );

            auto start = CLOCK::now();
            text.OnBoardModified();
            const double modification = millisecondsSince( start );

            const CATCH_UP catchUp = catchUpInSlices( text );

            start = CLOCK::now();
            std::optional<BOARD_HISTORY_TEXT::SNAPSHOT> snapshot = text.TakeSnapshot();
            const double                                snapshotMilliseconds = millisecondsSince( start );

            if( !snapshot )
            {
                std::printf( "  no snapshot after moving %s\n", name );
                return false;
            }

            start = CLOCK::now();
            lastText = snapshot->Join();
            const double join = millisecondsSince( start );

            if( run == 0 ) // the warm-up
                continue;

            figures.modification.push_back( modification );
            figures.catchUp.push_back( catchUp.totalMilliseconds );
            figures.longestSlice.push_back( catchUp.longestMilliseconds );
            figures.slices.push_back( static_cast<double>( catchUp.slices ) );
            figures.snapshot.push_back( snapshotMilliseconds );
            figures.join.push_back( join );
        }

        printEditFigures( name, figures );
        checkIdentity( lastText, name );
    }

    std::printf( "  the whole cache was emptied %llu times; %llu items formatted in %llu slices\n",
                 static_cast<unsigned long long>( text.GetCounters().WholeInvalidations() ),
                 static_cast<unsigned long long>( text.GetCounters().m_itemsFormatted ),
                 static_cast<unsigned long long>( text.GetCounters().m_slices ) );

    return isEveryTextIdentical;
}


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

    // The pool runs as it does in the editor, whose work this measures
    Pgm().InitPgm( true, true, POOL_PRIORITY::YIELDS_TO_INTERFACE );
    PROPERTY_MANAGER::Instance().Rebuild();

    // A commit reads the board editor's settings, as the editor's own tests register them
    Pgm().GetSettingsManager().RegisterSettings( new PCBNEW_SETTINGS, false );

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

    // The items to move: the track in the middle of the list, a footprint of two pads (R105 on the Jetson board, if
    // there is one) and the footprint with the most pads
    std::vector<std::pair<const char*, BOARD_ITEM*>> itemsToMove;

    if( !board->Tracks().empty() )
        itemsToMove.emplace_back( "one track moved", board->Tracks()[board->Tracks().size() / 2] );

    FOOTPRINT* small = board->FindFootprintByReference( wxS( "R105" ) );
    FOOTPRINT* largest = nullptr;

    for( FOOTPRINT* footprint : board->Footprints() )
    {
        if( !small && footprint->Pads().size() == 2 )
            small = footprint;

        if( !largest || footprint->Pads().size() > largest->Pads().size() )
            largest = footprint;
    }

    if( small )
        itemsToMove.emplace_back( "one small footprint moved", small );

    if( largest )
        itemsToMove.emplace_back( "the footprint with the most pads moved", largest );

    if( small )
        std::printf( "\nthe small footprint is %s (%zu pads); the largest %s (%zu pads)\n",
                     TO_UTF8( small->GetReference() ), small->Pads().size(),
                     largest ? TO_UTF8( largest->GetReference() ) : "none", largest ? largest->Pads().size() : 0 );

    const bool isEveryZoneIdentical = timeZoneFills( *board, repeat );
    const bool isEveryFootprintIdentical = timeFootprints( *board, repeat );
    const bool isFirstEditIdentical = timeFirstEditCatchUp( *board, repeat );
    const bool isLargeMoveIdentical = !largest || timeLargeFootprintMove( *board, repeat, largest );
    const bool isEveryKeptTextIdentical =
            timeKeptText( *board, repeat, itemsToMove ) && isFirstEditIdentical && isLargeMoveIdentical;

    std::printf( "\nthe kept text %s the whole format after every catching up checked\n",
                 isEveryKeptTextIdentical ? "equals" : "DOES NOT EQUAL" );
    std::printf( "one-minute load at the end %.2f\n", readOneMinuteLoad() );

    return finish( isEveryJoinIdentical && isEveryKeptTextIdentical && isEveryZoneIdentical && isEveryFootprintIdentical
                           ? 0
                           : 2 );
}

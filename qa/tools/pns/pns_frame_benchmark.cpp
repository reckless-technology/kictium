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
 * @file pns_frame_benchmark.cpp
 *
 * A headless benchmark of the interactive router's time per mouse move.
 *
 * It loads a board, builds a #PNS::ROUTER as the editor does (no window, and no view: the interface's display calls
 * do nothing), then replays a fixed cursor path through `ROUTER::Move()` and times every call with a steady clock.
 * One display frame at 60 Hz is 16.7 ms; a move that takes longer makes the route lag the hand.
 *
 * What is measured: `ROUTER::Move()` alone, which is the router's work for one mouse move. It does not include the
 * view update (`DisplayItem`, redraw), the tool's snapping, or the heads-up display, so a real frame costs at least
 * this much. The cursor is in free space: no end item is passed to `Move()`.
 *
 * The scenarios:
 *  - `route-shove`, `route-walkaround`, `route-highlight`: single-track routing from a pad, in each router mode
 *    (shove, walk around, highlight collisions).
 *  - `drag-shove`, `drag-walkaround`, `drag-highlight`: dragging a track segment from its midpoint, in each mode.
 *
 * The path is deterministic. Nothing is random but a fixed seed run through SplitMix64 (the generator is written out
 * here, not taken from the standard library, so every platform draws the same numbers). The start pads (or the
 * dragged segments) are picked from the board by sorted position, evenly spaced, so they do not depend on the order
 * the file lists them in. Each route is a random walk of `--moves` steps of 0.1 mm, snapped to a 0.025 mm grid, that
 * turns gently and now and then takes a 45 degree corner, and is kept inside the board outline. The program prints a
 * checksum of the whole path: two runs with the same checksum replayed the same cursor path. The path is a function
 * of the board file, the seed, `--routes` and `--moves`; keep those fixed to compare runs.
 *
 * Method: before measuring, each scenario replays `--warmup-routes` routes that are not counted (clearance caches
 * fill, the allocator settles). Then it runs `--repetitions` repetitions, each replaying every scenario once; the
 * scenario order rotates by one every repetition, so no mode always follows the same one. A repetition is a full
 * pass over the routes. For each scenario it reports the median, 95th percentile (nearest rank) and worst time over
 * all moves of all repetitions, and the lowest and highest per-repetition median, which is the spread of the run.
 *
 * How to run it (a build with `-DKICAD_BUILD_QA_TESTS=ON -DKICAD_BUILD_PNS_DEBUG_TOOL=ON`, target
 * `pns_frame_benchmark`):
 *
 *     pns_frame_benchmark --board demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard.kicad_pcb
 *
 * Run it on a quiet machine (no build running, no other load), at least three times, and compare the runs: one run's
 * figures are not a baseline. `--help` lists the options. The benchmark is not a ctest entry, because a large board
 * takes minutes to load and to replay.
 */

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include <wx/app.h>
#include <wx/filename.h>

#include <board_design_settings.h>
#include <lseq.h>
#include <pcb/board.h>
#include <pcb/footprint.h>
#include <pcb/pad.h>
#include <pcb/pcb_track.h>
#include <pcb/drc/drc_engine.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <project.h>
#include <project/project_local_settings.h>
#include <settings/settings_manager.h>
#include <wildcards_and_files_ext.h>

#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>


namespace
{

/// SplitMix64: a small generator with a fixed definition, so the path is the same on every platform.
class PATH_RANDOM
{
public:
    explicit PATH_RANDOM( uint64_t aSeed ) :
            m_state( aSeed )
    {
    }

    uint64_t NextInteger()
    {
        m_state += 0x9E3779B97F4A7C15ULL;
        uint64_t z = m_state;
        z = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
        z = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBULL;
        return z ^ ( z >> 31 );
    }

    /// A number in [0, 1).
    double NextUnit() { return static_cast<double>( NextInteger() >> 11 ) / 9007199254740992.0; }

private:
    uint64_t m_state;
};


constexpr double STEP_NANOMETERS = 100000.0; // 0.1 mm per mouse move
constexpr int    GRID_NANOMETERS = 25000;    // 0.025 mm snap grid
constexpr double MAX_TURN_RADIANS = 0.2;     // gentle turn, up to about 11 degrees a move
constexpr double CORNER_PROBABILITY = 0.04;  // a 45 degree corner, now and then
constexpr double ONE_FRAME_MILLISECONDS = 1000.0 / 60.0;


struct SCENARIO
{
    std::string   m_name;
    bool          m_isDrag;
    PNS::PNS_MODE m_mode;
};


const std::vector<SCENARIO>& allScenarios()
{
    static const std::vector<SCENARIO> scenarios = {
        { "route-shove", false, PNS::RM_Shove },
        { "route-walkaround", false, PNS::RM_Walkaround },
        { "route-highlight", false, PNS::RM_MarkObstacles },
        { "drag-shove", true, PNS::RM_Shove },
        { "drag-walkaround", true, PNS::RM_Walkaround },
        { "drag-highlight", true, PNS::RM_MarkObstacles },
    };

    return scenarios;
}


/// One route or drag: where it starts, the item under the start, and the cursor positions after it.
struct CURSOR_PATH
{
    BOARD_CONNECTED_ITEM* m_startItem = nullptr;
    PCB_LAYER_ID          m_layer = F_Cu;
    VECTOR2I              m_start;
    std::vector<VECTOR2I> m_moves;
};


struct OPTIONS
{
    std::string              m_boardPath;
    std::string              m_csvPath;
    std::vector<std::string> m_scenarioNames;
    uint64_t                 m_seed = 20261208;
    int                      m_routes = 6;
    int                      m_moves = 150;
    int                      m_warmupRoutes = 2;
    int                      m_repetitions = 4;
};


struct SCENARIO_RESULT
{
    std::vector<double> m_allMilliseconds;
    std::vector<double> m_repetitionMedians;
    int                 m_refusedStarts = 0;
    int                 m_refusedMoves = 0;
    int                 m_startedPaths = 0;
};


double percentile( std::vector<double> aValues, double aFraction )
{
    if( aValues.empty() )
        return 0.0;

    std::sort( aValues.begin(), aValues.end() );

    // Nearest rank: the smallest value with at least aFraction of the samples at or below it.
    size_t rank = static_cast<size_t>( std::ceil( aFraction * static_cast<double>( aValues.size() ) ) );
    rank = std::clamp<size_t>( rank, 1, aValues.size() );
    return aValues[rank - 1];
}


uint64_t foldChecksum( uint64_t aChecksum, int64_t aValue )
{
    // FNV-1a over the eight bytes of the value.
    for( int byte = 0; byte < 8; ++byte )
    {
        aChecksum ^= static_cast<uint64_t>( aValue >> ( 8 * byte ) ) & 0xFF;
        aChecksum *= 0x100000001B3ULL;
    }

    return aChecksum;
}


std::string cpuModel()
{
#ifdef __linux__
    std::ifstream cpuInfo( "/proc/cpuinfo" );
    std::string   line;

    while( std::getline( cpuInfo, line ) )
    {
        if( line.rfind( "model name", 0 ) == 0 )
        {
            size_t colon = line.find( ':' );

            if( colon != std::string::npos && colon + 2 <= line.size() )
                return line.substr( colon + 2 );
        }
    }
#endif
    return "unknown CPU";
}


/// Build the cursor path for one route or drag, starting at aStart.
CURSOR_PATH makePath( PATH_RANDOM& aRandom, BOARD_CONNECTED_ITEM* aItem, PCB_LAYER_ID aLayer, const VECTOR2I& aStart,
                      const BOX2I& aBounds, int aMoves )
{
    CURSOR_PATH path;
    path.m_startItem = aItem;
    path.m_layer = aLayer;
    path.m_start = aStart;

    double heading = aRandom.NextUnit() * 2.0 * M_PI;
    double x = aStart.x;
    double y = aStart.y;

    for( int move = 0; move < aMoves; ++move )
    {
        heading += ( aRandom.NextUnit() - 0.5 ) * 2.0 * MAX_TURN_RADIANS;

        if( aRandom.NextUnit() < CORNER_PROBABILITY )
            heading += ( aRandom.NextUnit() < 0.5 ? -1.0 : 1.0 ) * M_PI / 4.0;

        double nextX = x + STEP_NANOMETERS * std::cos( heading );
        double nextY = y + STEP_NANOMETERS * std::sin( heading );

        if( !aBounds.Contains( VECTOR2I( static_cast<int>( nextX ), static_cast<int>( nextY ) ) ) )
        {
            heading += M_PI;
            nextX = x + STEP_NANOMETERS * std::cos( heading );
            nextY = y + STEP_NANOMETERS * std::sin( heading );
        }

        x = nextX;
        y = nextY;

        int snappedX = static_cast<int>( std::llround( x / GRID_NANOMETERS ) ) * GRID_NANOMETERS;
        int snappedY = static_cast<int>( std::llround( y / GRID_NANOMETERS ) ) * GRID_NANOMETERS;
        path.m_moves.emplace_back( snappedX, snappedY );
    }

    return path;
}


/// Evenly spaced picks from a sorted list, so the choice does not depend on the file's item order.
template <typename T>
std::vector<T*> evenlySpaced( std::vector<T*> aItems, int aCount )
{
    std::vector<T*> picked;

    if( aItems.empty() || aCount <= 0 )
        return picked;

    for( int index = 0; index < aCount; ++index )
    {
        size_t position =
                ( static_cast<size_t>( index ) * 2 + 1 ) * aItems.size() / ( static_cast<size_t>( aCount ) * 2 );
        picked.push_back( aItems[position] );
    }

    return picked;
}


struct BENCHMARK_BOARD
{
    std::unique_ptr<SETTINGS_MANAGER> m_settingsManager;
    std::unique_ptr<BOARD>            m_board;
    std::shared_ptr<DRC_ENGINE>       m_drcEngine;
};


bool loadBoard( const std::string& aPath, BENCHMARK_BOARD& aOut )
{
    wxFileName boardName( wxString::FromUTF8( aPath ) );
    boardName.MakeAbsolute();

    wxFileName projectName( boardName );
    projectName.SetExt( FILEEXT::ProjectFileExtension );

    aOut.m_settingsManager = std::make_unique<SETTINGS_MANAGER>();
    aOut.m_settingsManager->LoadProject( projectName.GetFullPath() );
    PROJECT* project = aOut.m_settingsManager->GetProject( projectName.GetFullPath() );
    project->SetReadOnly();

    PCB_IO_KICAD_SEXPR io;
    aOut.m_board = io.LoadBoard( boardName.GetFullPath() );
    aOut.m_board->SetProject( project );

    aOut.m_drcEngine = std::make_shared<DRC_ENGINE>();

    BOARD_DESIGN_SETTINGS& designSettings = aOut.m_board->GetDesignSettings();
    designSettings.m_DRCEngine = aOut.m_drcEngine;
    designSettings.m_UseConnectedTrackWidth = project->GetLocalSettings().m_AutoTrackWidth;

    aOut.m_board->SynchronizeNetsAndNetClasses( true );

    aOut.m_drcEngine->SetBoard( aOut.m_board.get() );
    aOut.m_drcEngine->SetDesignSettings( &designSettings );

    wxFileName rulesName( boardName );
    rulesName.SetExt( FILEEXT::DesignRulesFileExtension );

    if( rulesName.FileExists() )
        aOut.m_drcEngine->InitEngine( rulesName );
    else
        aOut.m_drcEngine->InitEngine( wxFileName() );

    return true;
}


void printUsage()
{
    std::printf(
            "Usage: pns_frame_benchmark --board FILE.kicad_pcb [options]\n"
            "  --scenarios A,B,...  which scenarios to run, in this order (default: route-shove, route-walkaround,\n"
            "                       route-highlight, drag-shove, drag-walkaround, drag-highlight)\n"
            "  --repetitions N      passes over the scenarios, rotating their order each pass (default 4)\n"
            "  --routes N           routes or drags per pass (default 6)\n"
            "  --moves N            mouse moves per route or drag (default 150)\n"
            "  --warmup-routes N    uncounted routes before each scenario's first pass (default 2)\n"
            "  --seed N             seed of the cursor path (default 20261208)\n"
            "  --csv FILE           write one line per move: scenario,repetition,route,move,milliseconds\n" );
}


bool parseOptions( int aArgc, char** aArgv, OPTIONS& aOptions )
{
    for( int i = 1; i < aArgc; ++i )
    {
        std::string argument = aArgv[i];
        bool        hasValue = i + 1 < aArgc;

        if( argument == "--board" && hasValue )
            aOptions.m_boardPath = aArgv[++i];
        else if( argument == "--csv" && hasValue )
            aOptions.m_csvPath = aArgv[++i];
        else if( argument == "--seed" && hasValue )
            aOptions.m_seed = std::stoull( aArgv[++i] );
        else if( argument == "--routes" && hasValue )
            aOptions.m_routes = std::stoi( aArgv[++i] );
        else if( argument == "--moves" && hasValue )
            aOptions.m_moves = std::stoi( aArgv[++i] );
        else if( argument == "--warmup-routes" && hasValue )
            aOptions.m_warmupRoutes = std::stoi( aArgv[++i] );
        else if( argument == "--repetitions" && hasValue )
            aOptions.m_repetitions = std::stoi( aArgv[++i] );
        else if( argument == "--scenarios" && hasValue )
        {
            std::string list = aArgv[++i];
            size_t      begin = 0;

            while( begin <= list.size() )
            {
                size_t end = list.find( ',', begin );

                if( end == std::string::npos )
                    end = list.size();

                aOptions.m_scenarioNames.push_back( list.substr( begin, end - begin ) );
                begin = end + 1;
            }
        }
        else
            return false;
    }

    return !aOptions.m_boardPath.empty() && aOptions.m_routes > 0 && aOptions.m_moves > 0 && aOptions.m_repetitions > 0
           && aOptions.m_warmupRoutes >= 0;
}

} // namespace


int main( int aArgc, char** aArgv )
{
    OPTIONS options;

    if( !parseOptions( aArgc, aArgv, options ) )
    {
        printUsage();
        return 2;
    }

    wxApp::SetInstance( new wxAppConsole );
    wxInitialize( aArgc, aArgv );

    int exitCode = 0;

    {
        // The scenarios run in the order --scenarios names them (all of them, in the listed order, by default).
        std::vector<SCENARIO> scenarios;

        if( options.m_scenarioNames.empty() )
        {
            scenarios = allScenarios();
        }
        else
        {
            for( const std::string& name : options.m_scenarioNames )
            {
                for( const SCENARIO& scenario : allScenarios() )
                {
                    if( scenario.m_name == name )
                        scenarios.push_back( scenario );
                }
            }
        }

        if( scenarios.empty() )
        {
            std::fprintf( stderr, "No scenario matches --scenarios.\n" );
            wxUninitialize();
            return 2;
        }

        BENCHMARK_BOARD loaded;
        auto            loadStart = std::chrono::steady_clock::now();
        loadBoard( options.m_boardPath, loaded );
        double loadSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - loadStart ).count();

        BOARD* board = loaded.m_board.get();

        // Build the router as the editor does, with an interface that draws nothing.
        PNS_KICAD_IFACE_BASE  iface;
        PNS::ROUTING_SETTINGS routingSettings( nullptr, "" );
        PNS::ROUTER           router;

        iface.SetBoard( board );
        router.SetInterface( &iface );
        router.ClearWorld();

        auto syncStart = std::chrono::steady_clock::now();
        router.SyncWorld();
        double syncSeconds = std::chrono::duration<double>( std::chrono::steady_clock::now() - syncStart ).count();

        router.LoadSettings( &routingSettings );
        router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
        router.Sizes().SetTrackWidth( 250000 );

        BOX2I bounds = board->GetBoardEdgesBoundingBox();

        if( bounds.GetWidth() == 0 || bounds.GetHeight() == 0 )
            bounds = board->ComputeBoundingBox( true );

        // The starts: pads on copper with a net, and long enough track segments, sorted by position.
        std::vector<PAD*> pads;

        for( FOOTPRINT* footprint : board->Footprints() )
        {
            for( PAD* pad : footprint->Pads() )
            {
                if( pad->GetNetCode() > 0 && pad->IsOnCopperLayer() && pad->GetAttribute() == PAD_ATTRIB::SMD
                    && bounds.Contains( pad->GetPosition() ) )
                {
                    pads.push_back( pad );
                }
            }
        }

        std::sort( pads.begin(), pads.end(),
                   []( const PAD* aLeft, const PAD* aRight )
                   {
                       if( aLeft->GetPosition().x != aRight->GetPosition().x )
                           return aLeft->GetPosition().x < aRight->GetPosition().x;

                       if( aLeft->GetPosition().y != aRight->GetPosition().y )
                           return aLeft->GetPosition().y < aRight->GetPosition().y;

                       return aLeft->GetNumber() < aRight->GetNumber();
                   } );

        std::vector<PCB_TRACK*> segments;

        for( PCB_TRACK* track : board->Tracks() )
        {
            if( track->Type() == PCB_TRACE_T && track->GetNetCode() > 0 && track->GetLength() >= 2000000.0 )
                segments.push_back( track );
        }

        std::sort( segments.begin(), segments.end(),
                   []( const PCB_TRACK* aLeft, const PCB_TRACK* aRight )
                   {
                       if( aLeft->GetStart().x != aRight->GetStart().x )
                           return aLeft->GetStart().x < aRight->GetStart().x;

                       if( aLeft->GetStart().y != aRight->GetStart().y )
                           return aLeft->GetStart().y < aRight->GetStart().y;

                       return aLeft->GetEnd().x < aRight->GetEnd().x
                              || ( aLeft->GetEnd().x == aRight->GetEnd().x && aLeft->GetEnd().y < aRight->GetEnd().y );
                   } );

        // One set of paths per kind, drawn from the seed once, so every scenario of a kind replays the same paths.
        // The paths for warm-up come first, then the counted ones.
        int                      pathCount = options.m_warmupRoutes + options.m_routes;
        PATH_RANDOM              random( options.m_seed );
        std::vector<CURSOR_PATH> routePaths;
        std::vector<CURSOR_PATH> dragPaths;
        uint64_t                 checksum = 0xCBF29CE484222325ULL;

        for( PAD* pad : evenlySpaced( pads, pathCount ) )
        {
            PCB_LAYER_ID layer = pad->IsOnLayer( F_Cu ) ? F_Cu : B_Cu;

            if( !pad->IsOnLayer( layer ) )
                layer = LSET( pad->GetLayerSet() & LSET::AllCuMask() ).CuStack().front();

            routePaths.push_back( makePath( random, pad, layer, pad->GetPosition(), bounds, options.m_moves ) );
        }

        for( PCB_TRACK* segment : evenlySpaced( segments, pathCount ) )
        {
            VECTOR2I middle( ( segment->GetStart().x + segment->GetEnd().x ) / 2,
                             ( segment->GetStart().y + segment->GetEnd().y ) / 2 );

            dragPaths.push_back( makePath( random, segment, segment->GetLayer(), middle, bounds, options.m_moves ) );
        }

        for( const std::vector<CURSOR_PATH>* set : { &routePaths, &dragPaths } )
        {
            for( const CURSOR_PATH& path : *set )
            {
                checksum = foldChecksum( checksum, path.m_start.x );
                checksum = foldChecksum( checksum, path.m_start.y );

                for( const VECTOR2I& point : path.m_moves )
                {
                    checksum = foldChecksum( checksum, point.x );
                    checksum = foldChecksum( checksum, point.y );
                }
            }
        }

        std::printf( "pns_frame_benchmark\n" );
        std::printf( "cpu: %s\n", cpuModel().c_str() );
        std::printf( "board: %s\n",
                     wxFileName( wxString::FromUTF8( options.m_boardPath ) ).GetFullName().ToUTF8().data() );
        std::printf( "board items: %zu footprints, %zu tracks and vias, %zu start pads, %zu draggable segments\n",
                     board->Footprints().size(), board->Tracks().size(), pads.size(), segments.size() );
        std::printf( "load %.1f s, router world sync %.1f s\n", loadSeconds, syncSeconds );
        std::printf( "seed %llu, routes %d, moves %d, warm-up routes %d, repetitions %d\n",
                     static_cast<unsigned long long>( options.m_seed ), options.m_routes, options.m_moves,
                     options.m_warmupRoutes, options.m_repetitions );
        std::printf( "path checksum: %016llx (%zu routes, %zu drags)\n", static_cast<unsigned long long>( checksum ),
                     routePaths.size(), dragPaths.size() );

        if( routePaths.size() < static_cast<size_t>( pathCount )
            || dragPaths.size() < static_cast<size_t>( pathCount ) )
            std::printf( "warning: the board has too few start items for the requested routes\n" );

        std::ofstream csv;

        if( !options.m_csvPath.empty() )
        {
            csv.open( options.m_csvPath );
            csv << "scenario,repetition,route,move,milliseconds\n";
        }

        std::vector<SCENARIO_RESULT> results( scenarios.size() );

        // Replay one path: returns false when the router refused to start. Times go to aOut when it is not null.
        auto replay = [&]( const SCENARIO& aScenario, const CURSOR_PATH& aPath, SCENARIO_RESULT* aOut,
                           std::vector<double>* aRepetitionTimes, int aRepetition, int aRoute, size_t aScenarioIndex )
        {
            router.Settings().SetMode( aScenario.m_mode );

            PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( aPath.m_startItem );

            if( !startItem )
                return;

            int pnsLayer = iface.GetPNSLayerFromBoardLayer( aPath.m_layer );

            PNS::SIZES_SETTINGS sizes;
            iface.SetStartLayerFromPNS( pnsLayer );
            iface.ImportSizes( sizes, startItem, nullptr, aPath.m_start );
            router.UpdateSizes( sizes );

            bool didStart = aScenario.m_isDrag ? router.StartDragging( aPath.m_start, startItem, PNS::DM_ANY )
                                               : router.StartRouting( aPath.m_start, startItem, pnsLayer );

            if( !didStart )
            {
                if( aOut )
                    ++aOut->m_refusedStarts;

                return;
            }

            if( aOut )
                ++aOut->m_startedPaths;

            for( size_t moveIndex = 0; moveIndex < aPath.m_moves.size(); ++moveIndex )
            {
                auto   begin = std::chrono::steady_clock::now();
                bool   didMove = router.Move( aPath.m_moves[moveIndex], nullptr );
                double milliseconds =
                        std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - begin ).count();

                if( !aOut )
                    continue;

                aOut->m_allMilliseconds.push_back( milliseconds );
                aRepetitionTimes->push_back( milliseconds );

                if( !didMove )
                    ++aOut->m_refusedMoves;

                if( csv.is_open() )
                {
                    csv << scenarios[aScenarioIndex].m_name << ',' << aRepetition << ',' << aRoute << ',' << moveIndex
                        << ',' << milliseconds << '\n';
                }
            }

            router.StopRouting();
        };

        // Warm-up: the first routes of each scenario, uncounted.
        for( size_t scenarioIndex = 0; scenarioIndex < scenarios.size(); ++scenarioIndex )
        {
            const std::vector<CURSOR_PATH>& paths = scenarios[scenarioIndex].m_isDrag ? dragPaths : routePaths;

            for( int route = 0; route < options.m_warmupRoutes && route < static_cast<int>( paths.size() ); ++route )
                replay( scenarios[scenarioIndex], paths[route], nullptr, nullptr, 0, route, scenarioIndex );
        }

        for( int repetition = 0; repetition < options.m_repetitions; ++repetition )
        {
            for( size_t offset = 0; offset < scenarios.size(); ++offset )
            {
                size_t scenarioIndex = ( offset + static_cast<size_t>( repetition ) ) % scenarios.size();
                const std::vector<CURSOR_PATH>& paths = scenarios[scenarioIndex].m_isDrag ? dragPaths : routePaths;
                std::vector<double>             repetitionTimes;

                for( int route = 0; route < options.m_routes; ++route )
                {
                    size_t pathIndex = static_cast<size_t>( options.m_warmupRoutes + route );

                    if( pathIndex >= paths.size() )
                        break;

                    replay( scenarios[scenarioIndex], paths[pathIndex], &results[scenarioIndex], &repetitionTimes,
                            repetition, route, scenarioIndex );
                }

                results[scenarioIndex].m_repetitionMedians.push_back( percentile( repetitionTimes, 0.5 ) );
            }

            std::fprintf( stderr, "repetition %d of %d done\n", repetition + 1, options.m_repetitions );
        }

        std::printf( "\n%-18s %7s %9s %9s %9s %9s %9s %9s %9s  %s\n", "scenario", "moves", "median", "p95", "worst",
                     "rep-min", "rep-max", "frame>", "refused", "(milliseconds)" );

        for( size_t scenarioIndex = 0; scenarioIndex < scenarios.size(); ++scenarioIndex )
        {
            const SCENARIO_RESULT& result = results[scenarioIndex];

            if( result.m_allMilliseconds.empty() )
            {
                std::printf( "%-18s  no move was timed (%d starts refused)\n", scenarios[scenarioIndex].m_name.c_str(),
                             result.m_refusedStarts );
                continue;
            }

            size_t overFrame = static_cast<size_t>( std::count_if( result.m_allMilliseconds.begin(),
                                                                   result.m_allMilliseconds.end(),
                                                                   []( double aValue )
                                                                   {
                                                                       return aValue > ONE_FRAME_MILLISECONDS;
                                                                   } ) );
            double minimumMedian =
                    *std::min_element( result.m_repetitionMedians.begin(), result.m_repetitionMedians.end() );
            double maximumMedian =
                    *std::max_element( result.m_repetitionMedians.begin(), result.m_repetitionMedians.end() );

            std::printf( "%-18s %7zu %9.3f %9.3f %9.3f %9.3f %9.3f %8.1f%% %4d/%-4d\n",
                         scenarios[scenarioIndex].m_name.c_str(), result.m_allMilliseconds.size(),
                         percentile( result.m_allMilliseconds, 0.5 ), percentile( result.m_allMilliseconds, 0.95 ),
                         *std::max_element( result.m_allMilliseconds.begin(), result.m_allMilliseconds.end() ),
                         minimumMedian, maximumMedian,
                         100.0 * static_cast<double>( overFrame )
                                 / static_cast<double>( result.m_allMilliseconds.size() ),
                         result.m_refusedStarts, result.m_refusedMoves );
        }

        std::printf( "\nframe> is the share of moves slower than one 60 Hz frame (%.1f ms). refused is "
                     "starts refused / moves the router reported as failed.\n",
                     ONE_FRAME_MILLISECONDS );
    }

    wxUninitialize();
    return exitCode;
}

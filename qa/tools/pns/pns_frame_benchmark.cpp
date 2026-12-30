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
 *  - `retrace-shove`, `retrace-walkaround`, `retrace-highlight`: routing again a run of track the board already has,
 *    as a person would draw it. A run starts at the center of an SMD pad and goes on, on one layer, until a via, a pad
 *    or a branch. The runs are the `--retrace-count` nearest to the start of each counted route `--retrace-near`
 *    names, at least 3 mm long. For each, the run is taken off the board, the route starts at its pad, and the cursor
 *    follows the run's centerline in steps of 0.1 mm; the run is put back after. These run only when named.
 *  - `nudge-shove`, `nudge-walkaround`, `nudge-highlight`: dragging a track segment as a person moves one aside. The
 *    segments are the `--retrace-count` nearest by midpoint to the start of each counted route `--retrace-near`
 *    names, at least 2 mm long. Each is taken at its midpoint and moved square to itself in steps of 0.1 mm, out 2 mm
 *    to one side, across to 2 mm on the other, and back to where it started. These run only when named.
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
 *
 * Results, to show a change to the router keeps them: after every timed move the benchmark takes a fingerprint of the
 * router's proposed result (the items it would add and remove, and the head traces), writes it to the CSV file and
 * folds it into one checksum per scenario, printed at the end. Two builds that print the same checksum for a scenario
 * proposed the same board change at every move of it. The router has three wall-clock limits, so a result can depend
 * on the machine's speed: the time budget of a whole move (the routing setting `shove_time_limit`, 1 s), the
 * walk-around's per-cluster timeout and the topology's branch-following timeout (advanced settings, 100 ms and
 * 500 ms). A move that ran out of its budget is marked in the CSV file (`hit_deadline`) and counted at the end. To
 * compare results, lift all three: `--no-time-limits` lifts the first, and a `kicad_advanced` file in the version
 * directory (`10.99/`) of a settings directory named by `KICAD_CONFIG_HOME` raises the others to their maximums:
 *
 *     PNSProcessClusterTimeout=10000
 *     FollowBranchTimeoutMs=5000
 */

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <wx/app.h>
#include <wx/filename.h>

#include <board_design_settings.h>
#include <lseq.h>
#include <pcb/board.h>
#include <pcb/footprint.h>
#include <pcb/netinfo.h>
#include <pcb/pad.h>
#include <pcb/pcb_track.h>
#include <pcb/drc/drc_engine.h>
#include <pcb/pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <project.h>
#include <project/project_local_settings.h>
#include <settings/settings_manager.h>
#include <wildcards_and_files_ext.h>

#include <router/pns_arc.h>
#include <router/pns_dragger.h>
#include <router/pns_line_placer.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <router/pns_via.h>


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
constexpr double RETRACE_MINIMUM_NANOMETERS = 3000000.0; // a run of track worth retracing: 3 mm or longer
constexpr int    RETRACE_MAXIMUM_MOVES = 600;            // and at most 60 mm of it
constexpr double NUDGE_REACH_NANOMETERS = 2000000.0;     // a nudge moves its segment up to 2 mm to either side


struct SCENARIO
{
    std::string   m_name;
    bool          m_isDrag;
    bool          m_isRetrace; ///< routes along an existing run of track, removed for the route (see --retrace-near)
    bool          m_isNudge;   ///< drags a segment aside and back, as a person does (see --retrace-near)
    PNS::PNS_MODE m_mode;
};


const std::vector<SCENARIO>& allScenarios()
{
    static const std::vector<SCENARIO> scenarios = {
        { "route-shove", false, false, false, PNS::RM_Shove },
        { "route-walkaround", false, false, false, PNS::RM_Walkaround },
        { "route-highlight", false, false, false, PNS::RM_MarkObstacles },
        { "drag-shove", true, false, false, PNS::RM_Shove },
        { "drag-walkaround", true, false, false, PNS::RM_Walkaround },
        { "drag-highlight", true, false, false, PNS::RM_MarkObstacles },
        { "retrace-shove", false, true, false, PNS::RM_Shove },
        { "retrace-walkaround", false, true, false, PNS::RM_Walkaround },
        { "retrace-highlight", false, true, false, PNS::RM_MarkObstacles },
        { "nudge-shove", true, false, true, PNS::RM_Shove },
        { "nudge-walkaround", true, false, true, PNS::RM_Walkaround },
        { "nudge-highlight", true, false, true, PNS::RM_MarkObstacles },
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

    /// For a retrace: the run of track it routes along, taken off the board while it is routed
    std::vector<PCB_TRACK*> m_removedTracks;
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
    int                      m_onlyRoute = -1; ///< replay only this counted route, and no warm-up (for profiling)
    int                      m_moveStride = 1; ///< deliver every this many moves of a path, and its last
    int                      m_undoAhead = 0;  ///< before each move, take a step this far ahead and back
    bool                     m_listPaths = false;
    bool                     m_noTimeLimits = false;   ///< lift the move's time budget, for comparing results
    std::vector<int>         m_retraceNear = { 1, 4 }; ///< counted routes whose neighborhoods the retraces are in
    int                      m_retraceCount = 4;       ///< retraces in each neighborhood
};


struct SCENARIO_RESULT
{
    std::vector<double> m_allMilliseconds;
    std::vector<double> m_repetitionMedians;
    int                 m_refusedStarts = 0;
    int                 m_refusedMoves = 0;
    int                 m_deadlineMoves = 0; ///< moves that ran out of the router's time budget
    int                 m_startedPaths = 0;
    uint64_t            m_resultChecksum = 0xCBF29CE484222325ULL; ///< every move's result fingerprint, in order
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


uint64_t foldPoint( uint64_t aChecksum, const VECTOR2I& aPoint )
{
    return foldChecksum( foldChecksum( aChecksum, aPoint.x ), aPoint.y );
}


/// A fingerprint of one router item: its kind, layers, net and geometry, independent of where it lives in memory.
uint64_t itemFingerprint( const PNS::ITEM* aItem )
{
    uint64_t checksum = 0xCBF29CE484222325ULL;
    int      netCode = -1;

    if( aItem->Net() )
        netCode = static_cast<NETINFO_ITEM*>( aItem->Net() )->GetNetCode();

    checksum = foldChecksum( checksum, aItem->Kind() );
    checksum = foldChecksum( checksum, aItem->Layers().Start() );
    checksum = foldChecksum( checksum, aItem->Layers().End() );
    checksum = foldChecksum( checksum, netCode );

    switch( aItem->Kind() )
    {
    case PNS::ITEM::SEGMENT_T:
    {
        const PNS::SEGMENT* segment = static_cast<const PNS::SEGMENT*>( aItem );
        checksum = foldPoint( checksum, segment->Seg().A );
        checksum = foldPoint( checksum, segment->Seg().B );
        checksum = foldChecksum( checksum, segment->Width() );
        break;
    }

    case PNS::ITEM::ARC_T:
    {
        const PNS::ARC* arc = static_cast<const PNS::ARC*>( aItem );
        checksum = foldPoint( checksum, arc->CArc().GetP0() );
        checksum = foldPoint( checksum, arc->CArc().GetArcMid() );
        checksum = foldPoint( checksum, arc->CArc().GetP1() );
        checksum = foldChecksum( checksum, arc->Width() );
        break;
    }

    case PNS::ITEM::VIA_T:
    {
        const PNS::VIA* via = static_cast<const PNS::VIA*>( aItem );
        checksum = foldPoint( checksum, via->Pos() );
        checksum = foldChecksum( checksum, via->Diameter( via->Layers().Start() ) );
        checksum = foldChecksum( checksum, via->Drill() );
        break;
    }

    case PNS::ITEM::LINE_T:
    {
        const PNS::LINE* line = static_cast<const PNS::LINE*>( aItem );

        for( int index = 0; index < line->CLine().PointCount(); ++index )
            checksum = foldPoint( checksum, line->CLine().CPoint( index ) );

        checksum = foldChecksum( checksum, line->Width() );
        checksum = foldChecksum( checksum, line->EndsWithVia() ? 1 : 0 );

        if( line->EndsWithVia() )
            checksum = foldPoint( checksum, line->Via().Pos() );

        break;
    }

    default:
    {
        if( const SHAPE* shape = aItem->Shape( -1 ) )
        {
            BOX2I box = shape->BBox();
            checksum = foldPoint( checksum, box.GetOrigin() );
            checksum = foldPoint( checksum, box.GetEnd() );
        }

        break;
    }
    }

    return checksum;
}


/**
 * A fingerprint of the router's proposed result after a move: the items it would add to the board, the board items
 * it would remove, the head traces, and whether the move succeeded. Items are hashed one by one and the hashes sorted,
 * so the order the router keeps them in does not matter. Two builds that give the same fingerprint for every move
 * proposed the same board change at every move.
 */
/// Lengths of the router's proposed result after a move, in nanometers, to compare the quality of two builds' results.
struct RESULT_LENGTHS
{
    int64_t m_headLength = 0;  ///< the head traces, the route being drawn or the dragged trace
    int64_t m_addedLength = 0; ///< every segment and arc the result would add, shoved traces included
};


/// The length of a segment or arc item, or 0 for any other item.
int64_t itemLength( const PNS::ITEM* aItem )
{
    if( aItem->Kind() == PNS::ITEM::SEGMENT_T )
        return static_cast<int64_t>( static_cast<const PNS::SEGMENT*>( aItem )->Seg().Length() );

    if( aItem->Kind() == PNS::ITEM::ARC_T )
        return static_cast<int64_t>( std::llround( static_cast<const PNS::ARC*>( aItem )->CArc().GetLength() ) );

    return 0;
}


uint64_t resultFingerprint( PNS::ROUTER& aRouter, bool aDidMove, RESULT_LENGTHS& aLengths )
{
    std::vector<PNS::ITEM*> removed;
    std::vector<PNS::ITEM*> added;
    std::vector<PNS::ITEM*> heads;

    aRouter.GetUpdatedItems( removed, added, heads );

    std::vector<uint64_t> addedHashes;
    std::vector<uint64_t> removedHashes;
    std::vector<uint64_t> headHashes;

    for( const PNS::ITEM* item : added )
    {
        addedHashes.push_back( itemFingerprint( item ) );
        aLengths.m_addedLength += itemLength( item );
    }

    for( const PNS::ITEM* item : removed )
        removedHashes.push_back( itemFingerprint( item ) );

    for( PNS::ITEM* item : heads )
    {
        headHashes.push_back( itemFingerprint( item ) );

        if( item->Kind() == PNS::ITEM::LINE_T )
            aLengths.m_headLength += static_cast<const PNS::LINE*>( item )->CLine().Length();

        delete item; // GetUpdatedItems() hands out clones of the heads
    }

    uint64_t checksum = foldChecksum( 0xCBF29CE484222325ULL, aDidMove ? 1 : 0 );

    for( std::vector<uint64_t>* hashes : { &addedHashes, &removedHashes, &headHashes } )
    {
        std::sort( hashes->begin(), hashes->end() );
        checksum = foldChecksum( checksum, static_cast<int64_t>( hashes->size() ) );

        for( uint64_t hash : *hashes )
            checksum = foldChecksum( checksum, static_cast<int64_t>( hash ) );
    }

    return checksum;
}


// SCRATCH ONLY: every clearance violation of the proposed result, asked of the node at the resolver's own clearance
struct CHECK_RESULT
{
    int         m_violations = 0;
    int         m_newViolations = 0;
    int         m_worstShortfall = 0;
    std::string m_text;
};

static CHECK_RESULT checkResult( PNS::ROUTER& aRouter, bool aIsDrag )
{
    CHECK_RESULT out;
    PNS::NODE*   node = aIsDrag ? aRouter.GetDragger()->CurrentNode() : aRouter.Placer()->CurrentNode( true );

    if( !node )
        return out;

    std::vector<PNS::ITEM*> removed, added, heads;
    aRouter.GetUpdatedItems( removed, added, heads );

    auto collect = [&]( const PNS::ITEM* aItem, const PNS::NODE* aNode,
                        std::map<uint64_t, std::pair<int, std::string>>& aHits )
    {
        PNS::NODE::OBSTACLES          obstacles;
        PNS::COLLISION_SEARCH_OPTIONS opts;
        aNode->QueryColliding( aItem, obstacles, opts );

        for( const PNS::OBSTACLE& obstacle : obstacles )
        {
            if( obstacle.m_item->Net() == aItem->Net() && obstacle.m_item->Kind() != PNS::ITEM::HOLE_T )
                continue;

            if( obstacle.m_item->Marker() & PNS::MK_HEAD )
                continue;

            int actual = 0;
            int layer = aItem->Layers().Start();

            if( obstacle.m_item->Kind() == PNS::ITEM::SEGMENT_T || obstacle.m_item->Kind() == PNS::ITEM::ARC_T )
                layer = obstacle.m_item->Layers().Start();

            const SHAPE* mine = aItem->Shape( layer );
            const SHAPE* other = obstacle.m_item->Shape( layer );
            int          shortfall = 0;

            if( mine && other && other->Collide( mine, obstacle.m_clearance, &actual ) )
                shortfall = obstacle.m_clearance - actual;

            char text[200];
            std::snprintf(
                    text, sizeof( text ), "[kind %d net %d vs kind %d net %d clearance %d actual %d]",
                    (int) aItem->Kind(), aItem->Net() ? static_cast<NETINFO_ITEM*>( aItem->Net() )->GetNetCode() : -1,
                    (int) obstacle.m_item->Kind(),
                    obstacle.m_item->Net() ? static_cast<NETINFO_ITEM*>( obstacle.m_item->Net() )->GetNetCode() : -1,
                    obstacle.m_clearance, actual );
            uint64_t key = foldChecksum( itemFingerprint( obstacle.m_item ),
                                         aItem->Net() ? static_cast<NETINFO_ITEM*>( aItem->Net() )->GetNetCode() : -1 );
            auto&    entry = aHits[key];
            if( entry.second.empty() || shortfall > entry.first )
                entry = { shortfall, text };
        }
    };

    std::map<uint64_t, std::pair<int, std::string>> now, before;

    for( const PNS::ITEM* item : added )
    {
        if( item->OfKind( PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T | PNS::ITEM::VIA_T ) && !item->IsVirtual() )
            collect( item, node, now );
    }

    for( PNS::ITEM* item : heads )
    {
        if( item->Kind() == PNS::ITEM::LINE_T )
        {
            const PNS::LINE* line = static_cast<const PNS::LINE*>( item );

            for( int i = 0; i < line->CLine().SegmentCount(); ++i )
            {
                PNS::SEGMENT segment( *line, line->CLine().CSegment( i ) );
                collect( &segment, node, now );
            }

            char text[200];
            if( line->PointCount() )
                std::snprintf( text, sizeof( text ), "ends %d %d %d %d", line->CLine().CPoint( 0 ).x,
                               line->CLine().CPoint( 0 ).y, line->CLine().CLastPoint().x,
                               line->CLine().CLastPoint().y );
            else
                std::snprintf( text, sizeof( text ), "ends none" );
            out.m_text += text;
        }

        delete item;
    }

    for( const PNS::ITEM* item : removed )
    {
        if( item->OfKind( PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T | PNS::ITEM::VIA_T ) && !item->IsVirtual() )
            collect( item, aRouter.GetWorld(), before );
    }

    for( const auto& [key, hit] : now )
    {
        ++out.m_violations;

        if( !before.count( key ) )
        {
            ++out.m_newViolations;
            out.m_worstShortfall = std::max( out.m_worstShortfall, hit.first );
            out.m_text += " " + hit.second;
        }
    }

    return out;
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


/// A routed run of track as a person draws one: track segments on one layer, end to end, starting at the center of an
/// SMD pad of their net, and going on while exactly one other segment continues them and no via or pad is there.
struct TRACK_RUN
{
    PAD*                    m_pad = nullptr;
    PCB_LAYER_ID            m_layer = F_Cu;
    std::vector<PCB_TRACK*> m_tracks;
    std::vector<VECTOR2I>   m_points; ///< from the pad's center along the run
    double                  m_length = 0.0;
};


/// The runs of track that start on the pads given, in their order, at least aMinimumLength long.
std::vector<TRACK_RUN> findTrackRuns( BOARD* aBoard, const std::vector<PAD*>& aPads, double aMinimumLength )
{
    using END = std::tuple<int, int, int, int>; // net, layer, x, y

    std::map<END, std::vector<PCB_TRACK*>> segmentsAtEnd;
    std::set<std::tuple<int, int, int>>    stops; // net, x, y of the vias and pads, where a run ends

    for( PCB_TRACK* track : aBoard->Tracks() )
    {
        if( track->Type() == PCB_TRACE_T )
        {
            for( const VECTOR2I& end : { track->GetStart(), track->GetEnd() } )
                segmentsAtEnd[{ track->GetNetCode(), track->GetLayer(), end.x, end.y }].push_back( track );
        }
        else if( track->Type() == PCB_VIA_T )
        {
            stops.insert( { track->GetNetCode(), track->GetPosition().x, track->GetPosition().y } );
        }
    }

    for( PAD* pad : aPads )
        stops.insert( { pad->GetNetCode(), pad->GetPosition().x, pad->GetPosition().y } );

    std::vector<TRACK_RUN> runs;

    for( PAD* pad : aPads )
    {
        for( PCB_LAYER_ID layer : { F_Cu, B_Cu } )
        {
            if( !pad->IsOnLayer( layer ) )
                continue;

            auto first = segmentsAtEnd.find( { pad->GetNetCode(), layer, pad->GetPosition().x, pad->GetPosition().y } );

            if( first == segmentsAtEnd.end() || first->second.size() != 1 )
                continue;

            TRACK_RUN run;
            run.m_pad = pad;
            run.m_layer = layer;
            run.m_points.push_back( pad->GetPosition() );

            PCB_TRACK* current = first->second.front();
            VECTOR2I   from = pad->GetPosition();

            while( current )
            {
                VECTOR2I to = current->GetStart() == from ? current->GetEnd() : current->GetStart();
                run.m_tracks.push_back( current );
                run.m_points.push_back( to );
                run.m_length += ( to - from ).EuclideanNorm();
                from = to;

                PCB_TRACK* next = nullptr;
                auto       here = segmentsAtEnd.find( { pad->GetNetCode(), layer, to.x, to.y } );

                if( here != segmentsAtEnd.end() && here->second.size() == 2
                    && !stops.count( { pad->GetNetCode(), to.x, to.y } ) )
                {
                    next = here->second[0] == current ? here->second[1] : here->second[0];
                }

                // A loop back to a segment already in the run ends it
                if( next && std::find( run.m_tracks.begin(), run.m_tracks.end(), next ) != run.m_tracks.end() )
                    next = nullptr;

                current = next;
            }

            if( run.m_length >= aMinimumLength )
                runs.push_back( std::move( run ) );
        }
    }

    return runs;
}


/// The cursor path along a run of track: from its pad, every 0.1 mm along the run's centerline, snapped to the grid,
/// ending at the run's end. The run's tracks are taken off the board while it is routed.
CURSOR_PATH makeRetracePath( const TRACK_RUN& aRun, int aMaximumMoves )
{
    CURSOR_PATH path;
    path.m_startItem = aRun.m_pad;
    path.m_layer = aRun.m_layer;
    path.m_start = aRun.m_points.front();
    path.m_removedTracks = aRun.m_tracks;

    auto snap = []( double aValue )
    {
        return static_cast<int>( std::llround( aValue / GRID_NANOMETERS ) ) * GRID_NANOMETERS;
    };

    double segmentStart = 0.0;         // distance along the run to the start of this segment
    double nextMove = STEP_NANOMETERS; // distance along the run to the next move

    for( size_t index = 1; index < aRun.m_points.size(); ++index )
    {
        VECTOR2D from( aRun.m_points[index - 1] );
        VECTOR2D to( aRun.m_points[index] );
        double   length = ( to - from ).EuclideanNorm();

        for( ; length > 0.0 && nextMove <= segmentStart + length; nextMove += STEP_NANOMETERS )
        {
            VECTOR2D point = from + ( to - from ) * ( ( nextMove - segmentStart ) / length );
            path.m_moves.emplace_back( snap( point.x ), snap( point.y ) );
        }

        segmentStart += length;
    }

    path.m_moves.emplace_back( snap( aRun.m_points.back().x ), snap( aRun.m_points.back().y ) );

    if( static_cast<int>( path.m_moves.size() ) > aMaximumMoves )
        path.m_moves.resize( static_cast<size_t>( aMaximumMoves ) );

    return path;
}


/// The cursor path of a nudge: the segment taken at its midpoint and moved square to itself in steps of 0.1 mm,
/// snapped to the grid, out to aReach on one side, across to aReach on the other, and back to the midpoint.
CURSOR_PATH makeNudgePath( PCB_TRACK* aSegment, double aReach )
{
    CURSOR_PATH path;
    path.m_startItem = aSegment;
    path.m_layer = aSegment->GetLayer();
    path.m_start = VECTOR2I( ( aSegment->GetStart().x + aSegment->GetEnd().x ) / 2,
                             ( aSegment->GetStart().y + aSegment->GetEnd().y ) / 2 );

    VECTOR2D along( aSegment->GetEnd() - aSegment->GetStart() );
    VECTOR2D across = VECTOR2D( -along.y, along.x ) / along.EuclideanNorm();
    int      steps = static_cast<int>( std::lround( aReach / STEP_NANOMETERS ) );

    auto addMove = [&]( int aStep )
    {
        VECTOR2D point = VECTOR2D( path.m_start ) + across * ( aStep * STEP_NANOMETERS );
        path.m_moves.emplace_back( static_cast<int>( std::llround( point.x / GRID_NANOMETERS ) ) * GRID_NANOMETERS,
                                   static_cast<int>( std::llround( point.y / GRID_NANOMETERS ) ) * GRID_NANOMETERS );
    };

    for( int step = 1; step <= steps; ++step )
        addMove( step );

    for( int step = steps - 1; step >= -steps; --step )
        addMove( step );

    for( int step = -steps + 1; step <= 0; ++step )
        addMove( step );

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
            "                       route-highlight, drag-shove, drag-walkaround, drag-highlight; also\n"
            "                       retrace-shove, retrace-walkaround, retrace-highlight, nudge-shove,\n"
            "                       nudge-walkaround, nudge-highlight, run only when named)\n"
            "  --repetitions N      passes over the scenarios, rotating their order each pass (default 4)\n"
            "  --routes N           routes or drags per pass (default 6)\n"
            "  --moves N            mouse moves per route or drag (default 150)\n"
            "  --warmup-routes N    uncounted routes before each scenario's first pass (default 2)\n"
            "  --seed N             seed of the cursor path (default 20261208)\n"
            "  --only-route N       replay only counted route N (from 0) and skip the warm-up, for profiling; the\n"
            "                       paths stay those of the full run\n"
            "  --retrace-near A,B   the counted routes whose neighborhoods the retraces and nudges are in\n"
            "                       (default 1,4)\n"
            "  --retrace-count N    retraces, and nudges, in each neighborhood (default 4)\n"
            "  --list-paths         print where each route and drag starts\n"
            "  --move-stride N      deliver only every Nth move of each path, and its last, as a faster cursor\n"
            "                       would; the CSV keeps each move's index in the full path (default 1)\n"
            "  --undo-ahead N       before each move of a drag or route, take a step to the move N further on\n"
            "                       (or the path's last) and take it back; with --no-time-limits the results\n"
            "                       must match a run without it (default 0, off)\n"
            "  --no-time-limits     lift the move's time budget (see below), so results do not depend on speed\n"
            "  --csv FILE           write one line per move: scenario,repetition,route,move,milliseconds,x,y,\n"
            "                       did_move,result,head_length,added_length,hit_deadline (x, y and lengths in\n"
            "                       nanometers; result is a fingerprint of the result, head_length the length of\n"
            "                       the head traces, added_length that of every segment and arc the result would\n"
            "                       add, and hit_deadline 1 when the move ran out of its time budget)\n" );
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
        else if( argument == "--list-paths" )
            aOptions.m_listPaths = true;
        else if( argument == "--retrace-count" && hasValue )
            aOptions.m_retraceCount = std::stoi( aArgv[++i] );
        else if( argument == "--retrace-near" && hasValue )
        {
            std::string list = aArgv[++i];
            aOptions.m_retraceNear.clear();

            for( size_t begin = 0; begin <= list.size(); )
            {
                size_t end = list.find( ',', begin );

                if( end == std::string::npos )
                    end = list.size();

                aOptions.m_retraceNear.push_back( std::stoi( list.substr( begin, end - begin ) ) );
                begin = end + 1;
            }
        }
        else if( argument == "--no-time-limits" )
            aOptions.m_noTimeLimits = true;
        else if( argument == "--only-route" && hasValue )
            aOptions.m_onlyRoute = std::stoi( aArgv[++i] );
        else if( argument == "--move-stride" && hasValue )
            aOptions.m_moveStride = std::stoi( aArgv[++i] );
        else if( argument == "--undo-ahead" && hasValue )
            aOptions.m_undoAhead = std::stoi( aArgv[++i] );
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
           && aOptions.m_moveStride > 0 && aOptions.m_undoAhead >= 0 && aOptions.m_warmupRoutes >= 0
           && aOptions.m_retraceCount >= 0;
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
            for( const SCENARIO& scenario : allScenarios() )
            {
                if( !scenario.m_isRetrace && !scenario.m_isNudge )
                    scenarios.push_back( scenario );
            }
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

        if( options.m_noTimeLimits )
        {
            // Through the settings document, as a settings file would set it.
            routingSettings.Store();
            routingSettings.Set( "shove_time_limit", 1000000 );
            routingSettings.Load();
        }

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

        // The retraces: the runs of track starting nearest to each counted route named by --retrace-near, routed
        // again along their own centerline from their pad, with the run taken off the board. Only built when a
        // retrace scenario runs, so the other paths and their checksum do not depend on it.
        std::vector<CURSOR_PATH> retracePaths;
        uint64_t                 retraceChecksum = 0xCBF29CE484222325ULL;

        if( std::any_of( scenarios.begin(), scenarios.end(),
                         []( const SCENARIO& aScenario )
                         {
                             return aScenario.m_isRetrace;
                         } ) )
        {
            std::vector<TRACK_RUN> runs = findTrackRuns( board, pads, RETRACE_MINIMUM_NANOMETERS );
            std::set<const PAD*>   used;

            for( int nearRoute : options.m_retraceNear )
            {
                size_t anchorIndex = static_cast<size_t>( options.m_warmupRoutes + nearRoute );

                if( nearRoute < 0 || anchorIndex >= routePaths.size() )
                    continue;

                VECTOR2D                anchor( routePaths[anchorIndex].m_start );
                std::vector<TRACK_RUN*> nearest;

                for( TRACK_RUN& run : runs )
                {
                    if( !used.count( run.m_pad ) )
                        nearest.push_back( &run );
                }

                // Nearest first; runs are in the pads' sorted order, so a stable sort keeps ties deterministic
                std::stable_sort( nearest.begin(), nearest.end(),
                                  [&]( const TRACK_RUN* aLeft, const TRACK_RUN* aRight )
                                  {
                                      return ( VECTOR2D( aLeft->m_points.front() ) - anchor ).SquaredEuclideanNorm()
                                             < ( VECTOR2D( aRight->m_points.front() ) - anchor ).SquaredEuclideanNorm();
                                  } );

                for( int index = 0; index < options.m_retraceCount && index < static_cast<int>( nearest.size() );
                     ++index )
                {
                    used.insert( nearest[index]->m_pad );
                    retracePaths.push_back( makeRetracePath( *nearest[index], RETRACE_MAXIMUM_MOVES ) );
                }
            }

            for( const CURSOR_PATH& path : retracePaths )
            {
                for( const VECTOR2I& point : path.m_moves )
                {
                    retraceChecksum = foldChecksum( retraceChecksum, point.x );
                    retraceChecksum = foldChecksum( retraceChecksum, point.y );
                }
            }
        }

        // The nudges: the draggable segments whose midpoints are nearest to each counted route named by
        // --retrace-near, each moved aside and back. Only built when a nudge scenario runs, as the retraces are.
        std::vector<CURSOR_PATH> nudgePaths;
        uint64_t                 nudgeChecksum = 0xCBF29CE484222325ULL;

        if( std::any_of( scenarios.begin(), scenarios.end(),
                         []( const SCENARIO& aScenario )
                         {
                             return aScenario.m_isNudge;
                         } ) )
        {
            std::set<const PCB_TRACK*> used;

            auto middleOf = []( const PCB_TRACK* aSegment )
            {
                return ( VECTOR2D( aSegment->GetStart() ) + VECTOR2D( aSegment->GetEnd() ) ) / 2.0;
            };

            for( int nearRoute : options.m_retraceNear )
            {
                size_t anchorIndex = static_cast<size_t>( options.m_warmupRoutes + nearRoute );

                if( nearRoute < 0 || anchorIndex >= routePaths.size() )
                    continue;

                VECTOR2D                anchor( routePaths[anchorIndex].m_start );
                std::vector<PCB_TRACK*> nearest;

                for( PCB_TRACK* segment : segments )
                {
                    if( !used.count( segment ) )
                        nearest.push_back( segment );
                }

                // Nearest first; the segments are in sorted order, so a stable sort keeps ties deterministic
                std::stable_sort( nearest.begin(), nearest.end(),
                                  [&]( const PCB_TRACK* aLeft, const PCB_TRACK* aRight )
                                  {
                                      return ( middleOf( aLeft ) - anchor ).SquaredEuclideanNorm()
                                             < ( middleOf( aRight ) - anchor ).SquaredEuclideanNorm();
                                  } );

                for( int index = 0; index < options.m_retraceCount && index < static_cast<int>( nearest.size() );
                     ++index )
                {
                    used.insert( nearest[index] );
                    nudgePaths.push_back( makeNudgePath( nearest[index], NUDGE_REACH_NANOMETERS ) );
                }
            }

            for( const CURSOR_PATH& path : nudgePaths )
            {
                nudgeChecksum = foldChecksum( nudgeChecksum, path.m_start.x );
                nudgeChecksum = foldChecksum( nudgeChecksum, path.m_start.y );

                for( const VECTOR2I& point : path.m_moves )
                {
                    nudgeChecksum = foldChecksum( nudgeChecksum, point.x );
                    nudgeChecksum = foldChecksum( nudgeChecksum, point.y );
                }
            }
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

        if( !retracePaths.empty() )
        {
            size_t retraceMoves = 0;

            for( const CURSOR_PATH& path : retracePaths )
                retraceMoves += path.m_moves.size();

            std::printf( "retrace checksum: %016llx (%zu retraces, %zu moves)\n",
                         static_cast<unsigned long long>( retraceChecksum ), retracePaths.size(), retraceMoves );
        }

        if( !nudgePaths.empty() )
        {
            std::printf( "nudge checksum: %016llx (%zu nudges, %zu moves)\n",
                         static_cast<unsigned long long>( nudgeChecksum ), nudgePaths.size(),
                         nudgePaths.size() * nudgePaths.front().m_moves.size() );
        }

        if( routePaths.size() < static_cast<size_t>( pathCount )
            || dragPaths.size() < static_cast<size_t>( pathCount ) )
            std::printf( "warning: the board has too few start items for the requested routes\n" );

        if( options.m_listPaths )
        {
            for( const std::vector<CURSOR_PATH>* set : { &routePaths, &dragPaths, &retracePaths, &nudgePaths } )
            {
                for( size_t index = 0; index < set->size(); ++index )
                {
                    const CURSOR_PATH&    path = ( *set )[index];
                    BOARD_CONNECTED_ITEM* item = path.m_startItem;
                    bool                  isHandLike = set == &retracePaths || set == &nudgePaths;
                    int counted = static_cast<int>( index ) - ( isHandLike ? 0 : options.m_warmupRoutes );

                    std::printf( "%s %d (%s): start %.3f, %.3f mm on %s, net %s\n",
                                 set == &retracePaths ? "retrace"
                                 : set == &nudgePaths ? "nudge"
                                 : set == &routePaths ? "route"
                                                      : "drag",
                                 counted, counted < 0 ? "warm-up" : "counted", path.m_start.x / 1.0e6,
                                 path.m_start.y / 1.0e6, board->GetLayerName( path.m_layer ).ToUTF8().data(),
                                 item->GetNetname().ToUTF8().data() );
                }
            }
        }

        std::ofstream csv;

        if( !options.m_csvPath.empty() )
        {
            csv.open( options.m_csvPath );
            csv << "scenario,repetition,route,move,milliseconds,x,y,did_move,result,head_length,added_length,"
                   "hit_deadline\n";
        }

        std::vector<SCENARIO_RESULT> results( scenarios.size() );

        // Replay one path: returns false when the router refused to start. Times go to aOut when it is not null.
        auto replay = [&]( const SCENARIO& aScenario, const CURSOR_PATH& aPath, SCENARIO_RESULT* aOut,
                           std::vector<double>* aRepetitionTimes, int aRepetition, int aRoute, size_t aScenarioIndex )
        {
            router.Settings().SetMode( aScenario.m_mode );

            // A retrace routes where its run of track was: take the run off the board, and put it back after
            if( !aPath.m_removedTracks.empty() )
            {
                for( PCB_TRACK* track : aPath.m_removedTracks )
                    board->Remove( track, REMOVE_MODE::BULK );

                router.ClearWorld();
                router.SyncWorld();
            }

            auto restoreRun = [&]()
            {
                if( aPath.m_removedTracks.empty() )
                    return;

                for( PCB_TRACK* track : aPath.m_removedTracks )
                    board->Add( track, ADD_MODE::BULK_APPEND, true );

                router.ClearWorld();
                router.SyncWorld();
            };

            PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( aPath.m_startItem );

            if( !startItem )
            {
                restoreRun();
                return;
            }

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

                restoreRun();
                return;
            }

            if( aOut )
                ++aOut->m_startedPaths;

            for( size_t moveIndex = 0; moveIndex < aPath.m_moves.size(); ++moveIndex )
            {
                bool isLastMove = moveIndex + 1 == aPath.m_moves.size();

                if( !isLastMove && ( moveIndex + 1 ) % static_cast<size_t>( options.m_moveStride ) != 0 )
                    continue;

                PNS::DRAGGER* dragger =
                        aScenario.m_isDrag ? dynamic_cast<PNS::DRAGGER*>( router.GetDragger() ) : nullptr;
                PNS::LINE_PLACER* placer =
                        aScenario.m_isDrag ? nullptr : dynamic_cast<PNS::LINE_PLACER*>( router.Placer() );

                if( options.m_undoAhead > 0 && ( dragger || placer ) )
                {
                    size_t aheadIndex = std::min( moveIndex + static_cast<size_t>( options.m_undoAhead ),
                                                  aPath.m_moves.size() - 1 );

                    if( dragger )
                        dragger->BeginStep();
                    else
                        placer->BeginStep();

                    router.Move( aPath.m_moves[aheadIndex], nullptr );

                    if( dragger )
                        dragger->RollbackStep();
                    else
                        placer->RollbackStep();
                }

                auto   begin = std::chrono::steady_clock::now();
                bool   didMove = router.Move( aPath.m_moves[moveIndex], nullptr );
                double milliseconds =
                        std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - begin ).count();

                if( !aOut )
                    continue;

                RESULT_LENGTHS lengths;
                uint64_t       result = resultFingerprint( router, didMove, lengths );
                aOut->m_resultChecksum = foldChecksum( aOut->m_resultChecksum, static_cast<int64_t>( result ) );
                aOut->m_allMilliseconds.push_back( milliseconds );
                aRepetitionTimes->push_back( milliseconds );

                bool hitDeadline = router.StepDeadline().WasReached();

                if( const char* checkPath = std::getenv( "BENCH_CHECK_CSV" ) )
                {
                    static std::ofstream checkFile( checkPath );
                    CHECK_RESULT         check = checkResult( router, aScenario.m_isDrag );
                    checkFile << aScenario.m_name << ',' << aRepetition << ',' << aRoute << ',' << moveIndex << ','
                              << ( didMove ? 1 : 0 ) << ',' << check.m_violations << ',' << check.m_newViolations << ','
                              << check.m_worstShortfall << ',' << check.m_text << std::endl;
                }

                if( !didMove )
                    ++aOut->m_refusedMoves;

                if( hitDeadline )
                    ++aOut->m_deadlineMoves;

                if( csv.is_open() )
                {
                    char resultText[17];
                    std::snprintf( resultText, sizeof( resultText ), "%016llx",
                                   static_cast<unsigned long long>( result ) );
                    csv << scenarios[aScenarioIndex].m_name << ',' << aRepetition << ',' << aRoute << ',' << moveIndex
                        << ',' << milliseconds << ',' << aPath.m_moves[moveIndex].x << ',' << aPath.m_moves[moveIndex].y
                        << ',' << ( didMove ? 1 : 0 ) << ',' << resultText << ',' << lengths.m_headLength << ','
                        << lengths.m_addedLength << ',' << ( hitDeadline ? 1 : 0 ) << '\n';
                }
            }

            router.StopRouting();
            restoreRun();
        };

        // Warm-up: the first routes of each scenario, uncounted.
        for( size_t scenarioIndex = 0; scenarioIndex < scenarios.size() && options.m_onlyRoute < 0; ++scenarioIndex )
        {
            if( scenarios[scenarioIndex].m_isRetrace || scenarios[scenarioIndex].m_isNudge )
                continue;

            const std::vector<CURSOR_PATH>& paths = scenarios[scenarioIndex].m_isDrag ? dragPaths : routePaths;

            for( int route = 0; route < options.m_warmupRoutes && route < static_cast<int>( paths.size() ); ++route )
                replay( scenarios[scenarioIndex], paths[route], nullptr, nullptr, 0, route, scenarioIndex );
        }

        for( int repetition = 0; repetition < options.m_repetitions; ++repetition )
        {
            for( size_t offset = 0; offset < scenarios.size(); ++offset )
            {
                size_t          scenarioIndex = ( offset + static_cast<size_t>( repetition ) ) % scenarios.size();
                const SCENARIO& scenario = scenarios[scenarioIndex];
                const std::vector<CURSOR_PATH>& paths = scenario.m_isRetrace ? retracePaths
                                                        : scenario.m_isNudge ? nudgePaths
                                                        : scenario.m_isDrag  ? dragPaths
                                                                             : routePaths;
                bool                            isHandLike = scenario.m_isRetrace || scenario.m_isNudge;
                std::vector<double>             repetitionTimes;
                int routeCount = isHandLike ? static_cast<int>( paths.size() ) : options.m_routes;

                for( int route = 0; route < routeCount; ++route )
                {
                    if( options.m_onlyRoute >= 0 && route != options.m_onlyRoute )
                        continue;

                    size_t pathIndex = static_cast<size_t>( ( isHandLike ? 0 : options.m_warmupRoutes ) + route );

                    if( pathIndex >= paths.size() )
                        break;

                    replay( scenarios[scenarioIndex], paths[pathIndex], &results[scenarioIndex], &repetitionTimes,
                            repetition, route, scenarioIndex );
                }

                if( !repetitionTimes.empty() )
                    results[scenarioIndex].m_repetitionMedians.push_back( percentile( repetitionTimes, 0.5 ) );
            }

            std::fprintf( stderr, "repetition %d of %d done\n", repetition + 1, options.m_repetitions );
        }

        std::printf( "\n%-18s %7s %9s %9s %9s %9s %9s %9s %9s %8s  %s\n", "scenario", "moves", "median", "p95", "worst",
                     "rep-min", "rep-max", "frame>", "refused", "deadline", "(milliseconds)" );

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

            std::printf( "%-18s %7zu %9.3f %9.3f %9.3f %9.3f %9.3f %8.1f%% %4d/%-4d %8d\n",
                         scenarios[scenarioIndex].m_name.c_str(), result.m_allMilliseconds.size(),
                         percentile( result.m_allMilliseconds, 0.5 ), percentile( result.m_allMilliseconds, 0.95 ),
                         *std::max_element( result.m_allMilliseconds.begin(), result.m_allMilliseconds.end() ),
                         minimumMedian, maximumMedian,
                         100.0 * static_cast<double>( overFrame )
                                 / static_cast<double>( result.m_allMilliseconds.size() ),
                         result.m_refusedStarts, result.m_refusedMoves, result.m_deadlineMoves );
        }

        std::printf( "\nframe> is the share of moves slower than one 60 Hz frame (%.1f ms). refused is "
                     "starts refused / moves the router reported as failed. deadline is the moves that ran out of "
                     "the router's time budget.\n",
                     ONE_FRAME_MILLISECONDS );

        // The fingerprint of every move's proposed result, in order: two builds that print the same line for a
        // scenario proposed the same board change at every move of it (unless a move ran out of its time budget,
        // which makes a result depend on the machine's speed).
        std::printf( "\nresult checksums:" );

        for( size_t scenarioIndex = 0; scenarioIndex < scenarios.size(); ++scenarioIndex )
        {
            std::printf( " %s %016llx", scenarios[scenarioIndex].m_name.c_str(),
                         static_cast<unsigned long long>( results[scenarioIndex].m_resultChecksum ) );
        }

        std::printf( "\n" );
    }

    wxUninitialize();
    return exitCode;
}

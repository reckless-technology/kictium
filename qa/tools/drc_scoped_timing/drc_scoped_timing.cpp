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
 * Timing harness for scoped (on-line) DRC. It loads one board and times, each as the median of
 * a number of repeats after a discarded warm-up:
 *
 *   (a) a full batch DRC run, with the time of each provider;
 *   (b) the cache generator alone, the copper item R-tree rebuild alone and the connectivity
 *       build alone (the cache generator's two largest whole-board steps);
 *   (c) the work a scoped run of one moved footprint needs with the engine as it stands plus the
 *       cheapest scoping: the copper tree rebuilt, then the clearance queries and rule lookups of
 *       the footprint's own copper items and of every copper item within reach of them;
 *   (d) the engine's own scoped run of that moved footprint, after the cache reset a commit makes;
 *   (e) the tree an incremental update would build instead: the moved items alone.
 *
 * It prints the one-minute load average before every measurement, because a figure taken on a
 * busy machine is an upper bound and not a figure to quote.  It is not run by ctest.
 */

#include <algorithm>
#include <atomic>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <string>
#include <vector>

#include <wx/cmdline.h>
#include <wx/filename.h>
#include <wx/init.h>
#include <wx/log.h>

#include <core/profile.h>
#include <pgm_base.h>
#include <properties/property_mgr.h>
#include <settings/settings_manager.h>
#include <string_utils.h>
#include <thread_pool.h>
#include <wildcards_and_files_ext.h>
#include <wx_log_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_cache_generator.h>
#include <drc/drc_copper_item_tree.h>
#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rtree.h>
#include <footprint.h>
#include <length_delay_calculation/length_delay_calculation.h>
#include <pad.h>
#include <pcb_field.h>
#include <pcb_track.h>
#include <zone.h>

#include <pcb_utils/board_file_utils.h>

#include "../drc_benchmark/trace_capture.h"


namespace
{

struct TIMING_PGM : public PGM_BASE
{
    void MacOpenFile( const wxString& aFileName [[maybe_unused]] ) override {}
};


TIMING_PGM g_program;


double readOneMinuteLoad()
{
    double load = -1.0;

#ifndef _WIN32
    // Linux and macOS alike (/proc/loadavg is Linux only)
    if( getloadavg( &load, 1 ) != 1 )
        load = -1.0;
#endif

    return load;
}


struct SUMMARY
{
    double median = 0.0;
    double minimum = 0.0;
    double maximum = 0.0;
    double percentile95 = 0.0; ///< Nearest rank
};


SUMMARY summarize( std::vector<double> aValues )
{
    SUMMARY summary;

    if( aValues.empty() )
        return summary;

    std::sort( aValues.begin(), aValues.end() );

    size_t count = aValues.size();

    summary.median = ( count % 2 ) ? aValues[count / 2] : 0.5 * ( aValues[count / 2 - 1] + aValues[count / 2] );
    summary.minimum = aValues.front();
    summary.maximum = aValues.back();
    summary.percentile95 = aValues[static_cast<size_t>( std::ceil( 0.95 * count ) ) - 1];

    return summary;
}


void printRow( const char* aLabel, const std::vector<double>& aSamples, double aLoad )
{
    SUMMARY summary = summarize( aSamples );

    std::printf( "%-52s median %10.2f ms  min %10.2f  p95 %10.2f  max %10.2f  (n=%zu, load %.2f)\n", aLabel,
                 summary.median, summary.minimum, summary.percentile95, summary.maximum, aSamples.size(), aLoad );
}


/// Time @p aWork @p aRepeat times after one discarded warm-up, in milliseconds
std::vector<double> timeRepeated( int aRepeat, const std::function<void()>& aWork )
{
    std::vector<double> samples;

    aWork();

    for( int ii = 0; ii < aRepeat; ++ii )
    {
        PROF_TIMER timer;
        aWork();
        timer.Stop();
        samples.push_back( timer.msecs() );
    }

    return samples;
}


LSET copperLayersOf( BOARD_ITEM* aItem, const LSET& aBoardCopperLayers )
{
    // A pad's hole pierces every copper layer, as in the cache generator
    if( aItem->Type() == PCB_PAD_T && static_cast<PAD*>( aItem )->HasHole() )
        return aBoardCopperLayers;

    return aItem->GetLayerSet() & aBoardCopperLayers;
}


/// The footprint's own items that the copper item tree holds
std::vector<BOARD_ITEM*> copperItemsOf( FOOTPRINT* aFootprint, const LSET& aBoardCopperLayers )
{
    std::vector<BOARD_ITEM*> items;

    for( PAD* pad : aFootprint->Pads() )
        items.push_back( pad );

    for( BOARD_ITEM* item : aFootprint->GraphicalItems() )
    {
        if( ( item->GetLayerSet() & aBoardCopperLayers ).any() )
            items.push_back( item );
    }

    for( PCB_FIELD* field : aFootprint->GetFields() )
    {
        if( field->IsVisible() && ( field->GetLayerSet() & aBoardCopperLayers ).any() )
            items.push_back( field );
    }

    return items;
}


struct SCOPED_ESTIMATE
{
    size_t scopeItems = 0;
    size_t affectedItems = 0;
    size_t candidatePairs = 0;
    size_t zonePairs = 0;
};


/**
 * The clearance work of a scoped run of @p aFootprint, the cheapest way the current engine
 * allows: the footprint's copper items and every copper item the tree finds within the largest
 * clearance of them each run their own copper query, look up the clearance rule of each
 * candidate and collide the two shapes, and do the same against the copper zones near them.
 */
SCOPED_ESTIMATE scopedClearanceWork( BOARD* aBoard, DRC_ENGINE* aEngine, FOOTPRINT* aFootprint )
{
    SCOPED_ESTIMATE                  estimate;
    LSET                             boardCopperLayers = LSET::AllCuMask( aBoard->GetCopperLayerCount() );
    const std::shared_ptr<DRC_RTREE> tree = aBoard->m_CopperItemRTreeCache;
    int                              largestClearance = aBoard->m_DRCMaxClearance;

    std::vector<BOARD_ITEM*> scope = copperItemsOf( aFootprint, boardCopperLayers );
    std::set<BOARD_ITEM*>    affected( scope.begin(), scope.end() );

    estimate.scopeItems = scope.size();

    for( BOARD_ITEM* item : scope )
    {
        for( PCB_LAYER_ID layer : copperLayersOf( item, boardCopperLayers ) )
        {
            tree->QueryColliding(
                    item, layer, layer, nullptr,
                    [&]( BOARD_ITEM* other ) -> bool
                    {
                        affected.insert( other );
                        return true;
                    },
                    largestClearance );
        }
    }

    estimate.affectedItems = affected.size();

    for( BOARD_ITEM* item : affected )
    {
        int itemNet = item->IsConnected() ? static_cast<BOARD_CONNECTED_ITEM*>( item )->GetNetCode() : -1;

        for( PCB_LAYER_ID layer : copperLayersOf( item, boardCopperLayers ) )
        {
            std::shared_ptr<SHAPE> shape = item->GetEffectiveShape( layer );

            if( !shape )
                continue;

            tree->QueryCollidingPreparedCopper(
                    item, shape, layer,
                    [&]( BOARD_ITEM* other ) -> bool
                    {
                        return !( other->IsConnected()
                                  && static_cast<BOARD_CONNECTED_ITEM*>( other )->GetNetCode() == itemNet );
                    },
                    [&]( BOARD_ITEM* other, const std::shared_ptr<SHAPE>& aPreparedOther ) -> bool
                    {
                        DRC_CONSTRAINT constraint = aEngine->EvalRules( CLEARANCE_CONSTRAINT, item, other, layer );
                        int            actual = 0;
                        VECTOR2I       position;

                        shape->Collide( aPreparedOther.get(), constraint.GetValue().Min(), &actual, &position );
                        ++estimate.candidatePairs;
                        return true;
                    },
                    largestClearance );

            BOX2I worstCase = item->GetBoundingBox();
            worstCase.Inflate( largestClearance );

            auto zonesOnLayer = aBoard->m_DRCCopperZonesByLayer.find( layer );

            if( zonesOnLayer == aBoard->m_DRCCopperZonesByLayer.end() )
                continue;

            for( ZONE* zone : zonesOnLayer->second )
            {
                if( !worstCase.Intersects( zone->GetBoundingBox() ) )
                    continue;

                if( zone->GetNetCode() && zone->GetNetCode() == itemNet )
                    continue;

                DRC_RTREE* zoneTree = aBoard->GetCopperZoneRTree( zone );

                if( !zoneTree )
                    continue;

                DRC_CONSTRAINT constraint = aEngine->EvalRules( CLEARANCE_CONSTRAINT, item, zone, layer );
                int            clearance = constraint.GetValue().Min();
                int            actual = 0;
                VECTOR2I       position;

                zoneTree->QueryColliding( item->GetBoundingBox(), shape.get(), layer, clearance, &actual, &position );
                ++estimate.zonePairs;
            }
        }
    }

    for( PAD* pad : aFootprint->Pads() )
    {
        if( !pad->HasHole() )
            continue;

        aEngine->EvalRules( HOLE_SIZE_CONSTRAINT, pad, nullptr, UNDEFINED_LAYER );
        aEngine->EvalRules( ANNULAR_WIDTH_CONSTRAINT, pad, nullptr, UNDEFINED_LAYER );
    }

    return estimate;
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
    board->GetLengthCalculation()->SynchronizeTuningProfileProperties();

    if( board->GetProject() )
    {
        std::unordered_set<wxString> unused;
        board->SynchronizeComponentClasses( unused );
    }

    return board;
}


/// The footprints to move: the one with the most pads, one with the median pad count, and any named
std::vector<FOOTPRINT*> chooseFootprints( BOARD* aBoard, const std::vector<wxString>& aReferences, bool aNamedOnly )
{
    std::vector<FOOTPRINT*> byPadCount( aBoard->Footprints().begin(), aBoard->Footprints().end() );

    std::stable_sort( byPadCount.begin(), byPadCount.end(),
                      []( FOOTPRINT* aFirst, FOOTPRINT* aSecond )
                      {
                          return aFirst->Pads().size() < aSecond->Pads().size();
                      } );

    std::vector<FOOTPRINT*> chosen;

    if( !byPadCount.empty() && !aNamedOnly )
    {
        chosen.push_back( byPadCount.back() );
        chosen.push_back( byPadCount[byPadCount.size() / 2] );
    }

    for( const wxString& reference : aReferences )
    {
        for( FOOTPRINT* footprint : aBoard->Footprints() )
        {
            if( footprint->GetReference() == reference )
                chosen.push_back( footprint );
        }
    }

    return chosen;
}

} // namespace


#include "online_measure.inc"


int main( int argc, char** argv )
{
    wxInitialize( argc, argv );
    std::setlocale( LC_ALL, "C" );
    std::setvbuf( stdout, nullptr, _IOLBF, 0 );

    SetPgm( &g_program );

    // The pool runs as it does in the editor, whose work this measures
    Pgm().InitPgm( true, true, POOL_PRIORITY::YIELDS_TO_INTERFACE );
    PROPERTY_MANAGER::Instance().Rebuild();

    static const wxCmdLineEntryDesc commandLine[] = {
        { wxCMD_LINE_OPTION, nullptr, "repeat", "timed repeats after one warm-up (default 7)", wxCMD_LINE_VAL_NUMBER,
          wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_OPTION, nullptr, "batch-repeat", "timed repeats of the full batch run (default 3)",
          wxCMD_LINE_VAL_NUMBER, wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_OPTION, nullptr, "footprint", "also move this reference (may be given more than once)",
          wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_PARAM_MULTIPLE },
        { wxCMD_LINE_OPTION, nullptr, "offset-mm", "how far each footprint is moved, in mm (default 0.25)",
          wxCMD_LINE_VAL_DOUBLE, wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_SWITCH, nullptr, "skip-batch", "skip (a), the full batch run", wxCMD_LINE_VAL_NONE,
          wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_SWITCH, nullptr, "named-only", "move only the footprints named with --footprint",
          wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_SWITCH, nullptr, "online",
          "only the on-line runs: (g) and (h), or with --named-only (k) and (m) for each --footprint",
          wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_SWITCH, nullptr, "pool-priority",
          "only (l): the ratsnest recalculation beside a whole-board run, with and without pool priority",
          wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },
        { wxCMD_LINE_OPTION, nullptr, "ratsnest-samples", "samples per condition and pass for (l) (default 40)",
          wxCMD_LINE_VAL_NUMBER, wxCMD_LINE_PARAM_OPTIONAL },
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

    long   repeat = 7;
    long   batchRepeat = 3;
    double offsetMm = 0.25;

    parser.Found( "repeat", &repeat );
    parser.Found( "batch-repeat", &batchRepeat );
    parser.Found( "offset-mm", &offsetMm );

    std::vector<wxString> references;

    for( const wxCmdLineArg& arg : parser.GetArguments() )
    {
        if( arg.GetKind() == wxCMD_LINE_OPTION && arg.GetLongName() == wxS( "footprint" ) )
            references.push_back( arg.GetStrVal() );
    }

    wxFileName boardName( parser.GetParam( 0 ) );
    boardName.MakeAbsolute();

    std::printf( "board: %s\n", TO_UTF8( boardName.GetFullName() ) );
    std::printf( "threads in the pool: %zu\n", static_cast<size_t>( GetKiCadThreadPool().get_thread_count() ) );

    std::unique_ptr<BOARD> board = loadBoard( boardName, Pgm().GetSettingsManager() );

    if( !board )
        return finish( 1 );

    wxFileName rulesName( boardName );
    rulesName.SetExt( FILEEXT::DesignRulesFileExtension );

    std::shared_ptr<DRC_ENGINE> engine = std::make_shared<DRC_ENGINE>( board.get(), &board->GetDesignSettings() );
    board->GetDesignSettings().m_DRCEngine = engine;
    engine->InitEngine( rulesName.Exists() ? rulesName : wxFileName() );

    std::atomic<int> violationCount( 0 );

    engine->SetViolationHandler(
            [&]( const std::shared_ptr<DRC_ITEM>&, const VECTOR2I&, int, const std::function<void( PCB_MARKER* )>& )
            {
                violationCount.fetch_add( 1 );
            } );

    std::printf( "tracks and vias %zu, footprints %zu, zones %zu, copper layers %d\n", board->Tracks().size(),
                 board->Footprints().size(), board->Zones().size(), board->GetCopperLayerCount() );

    if( parser.Found( "pool-priority" ) )
    {
        long samples = 40;
        parser.Found( "ratsnest-samples", &samples );

        engine->ClearViolationHandler();

        std::vector<FOOTPRINT*> chosen = chooseFootprints( board.get(), references, !references.empty() );

        if( !chosen.empty() )
        {
            measureRatsnestUnderLoad( board.get(), boardName, rulesName.Exists() ? rulesName : wxFileName(), chosen[0],
                                      static_cast<int>( samples ), 2 );
        }

        std::printf( "\nload average at the end: %.2f\n", readOneMinuteLoad() );
        return finish( 0 );
    }

    if( parser.Found( "online" ) )
    {
        wxFileName rules = rulesName.Exists() ? rulesName : wxFileName();
        engine->ClearViolationHandler();

        if( parser.Found( "named-only" ) )
        {
            for( FOOTPRINT* footprint : chooseFootprints( board.get(), references, true ) )
            {
                measureCollectFootprint( board.get(), *engine, footprint, static_cast<int>( repeat ) );
                measureCommittedMove( board.get(), *engine, footprint, static_cast<int>( repeat ),
                                      pcbIUScale.mmToIU( offsetMm ) );
            }
        }
        else
        {
            double median = 0.0;
            measureWholeBoard( board.get(), *engine, static_cast<int>( batchRepeat ), rules, median );
            measureCancelLatency( board.get(), *engine, median, static_cast<int>( repeat ) );
        }

        std::printf( "\nload average at the end: %.2f\n", readOneMinuteLoad() );
        return finish( 0 );
    }

    // (a) the full batch run, with each provider's time
    if( !parser.Found( "skip-batch" ) )
    {
        std::map<wxString, std::vector<double>> providerSamples;
        std::vector<double>                     batchSamples;
        double                                  load = readOneMinuteLoad();

        wxLog::AddTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        for( long ii = 0; ii <= batchRepeat; ++ii )
        {
            DRC_PROFILE_LOG profileLog;

            violationCount = 0;

            PROF_TIMER timer;
            {
                SCOPED_WXLOG_TARGET logOverride( &profileLog );
                engine->RunTests( EDA_UNITS::MM, true, false );
            }
            timer.Stop();

            if( ii == 0 )
                continue; // warm-up

            batchSamples.push_back( timer.msecs() );

            for( const auto& [name, milliseconds] : profileLog.ProviderMs() )
                providerSamples[name].push_back( milliseconds );
        }

        wxLog::RemoveTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        std::printf( "\n(a) full batch DRC, %d violations\n", violationCount.load() );
        printRow( "batch RunTests", batchSamples, load );

        std::vector<std::pair<double, wxString>> byTime;

        for( const auto& [name, samples] : providerSamples )
            byTime.emplace_back( summarize( samples ).median, name );

        std::sort( byTime.rbegin(), byTime.rend() );

        for( const auto& [median, name] : byTime )
            printRow( TO_UTF8( wxS( "  provider " ) + name ), providerSamples[name], load );
    }
    else
    {
        engine->RunTests( EDA_UNITS::MM, true, false ); // the caches the rest of the run reads
    }

    // (b) the cache generator, the copper tree alone and the connectivity build alone
    DRC_CACHE_GENERATOR cacheGenerator;
    cacheGenerator.SetDRCEngine( engine.get() );

    std::printf( "\n(b) caches\n" );

    double load = readOneMinuteLoad();
    printRow( "cache generator Run()",
              timeRepeated( repeat,
                            [&]()
                            {
                                cacheGenerator.Run();
                            } ),
              load );

    load = readOneMinuteLoad();
    printRow( "copper item R-tree rebuild alone",
              timeRepeated( repeat,
                            [&]()
                            {
                                cacheGenerator.RebuildCopperItemTree();
                            } ),
              load );

    load = readOneMinuteLoad();
    printRow( "connectivity Build alone",
              timeRepeated( repeat,
                            [&]()
                            {
                                board->GetConnectivity()->Build( board.get() );
                            } ),
              load );

    // A commit clears every one of the board's DRC caches, the zone fill trees among them
    load = readOneMinuteLoad();
    printRow( "copper zone fill R-trees alone, one thread",
              timeRepeated( repeat,
                            [&]()
                            {
                                for( ZONE* zone : board->m_DRCCopperZones )
                                {
                                    DRC_RTREE fillTree;

                                    zone->GetLayerSet().RunOnLayers(
                                            [&]( PCB_LAYER_ID layer )
                                            {
                                                if( IsCopperLayer( layer ) )
                                                    fillTree.Insert( zone, layer, CLEARANCE_CONSTRAINT );
                                            } );

                                    fillTree.Build();
                                }
                            } ),
              load );

    load = readOneMinuteLoad();
    printRow( "courtyard caches of every footprint, one thread",
              timeRepeated( repeat,
                            [&]()
                            {
                                for( FOOTPRINT* footprint : board->Footprints() )
                                    footprint->BuildCourtyardCaches();
                            } ),
              load );

    // (c) and (d) one moved footprint
    VECTOR2I offset( pcbIUScale.mmToIU( offsetMm ), 0 );

    for( FOOTPRINT* footprint : chooseFootprints( board.get(), references, parser.Found( "named-only" ) ) )
    {
        std::printf( "\n(c) move %s (%zu pads) by %.2f mm\n", TO_UTF8( footprint->GetReference() ),
                     footprint->Pads().size(), offsetMm );

        SCOPED_ESTIMATE     estimate;
        std::vector<double> treeSamples;
        std::vector<double> workSamples;
        std::vector<double> totalSamples;

        load = readOneMinuteLoad();

        for( long ii = 0; ii <= repeat; ++ii )
        {
            // Alternate the direction, so the footprint ends where it started
            footprint->Move( ( ii % 2 ) ? -offset : offset );

            PROF_TIMER total;
            PROF_TIMER tree;
            cacheGenerator.RebuildCopperItemTree();
            tree.Stop();

            footprint->BuildCourtyardCaches();

            PROF_TIMER work;
            estimate = scopedClearanceWork( board.get(), engine.get(), footprint );
            work.Stop();
            total.Stop();

            if( ii == 0 )
                continue;

            treeSamples.push_back( tree.msecs() );
            workSamples.push_back( work.msecs() );
            totalSamples.push_back( total.msecs() );
        }

        if( repeat % 2 == 0 )
            footprint->Move( -offset );

        std::printf( "scope items %zu, affected items %zu, candidate pairs %zu, zone pairs %zu\n", estimate.scopeItems,
                     estimate.affectedItems, estimate.candidatePairs, estimate.zonePairs );
        printRow( "  copper tree rebuild", treeSamples, load );
        printRow( "  clearance work of the affected items", workSamples, load );
        printRow( "  total", totalSamples, load );

        // (e) an incremental tree: only the moved items in a small tree beside the unchanged one
        LSET boardCopperLayers = LSET::AllCuMask( board->GetCopperLayerCount() );

        load = readOneMinuteLoad();
        printRow( "  (e) a tree of the moved copper items alone",
                  timeRepeated( repeat,
                                [&]()
                                {
                                    DRC_RTREE delta;

                                    for( BOARD_ITEM* item : copperItemsOf( footprint, boardCopperLayers ) )
                                    {
                                        for( PCB_LAYER_ID layer : copperLayersOf( item, boardCopperLayers ) )
                                        {
                                            delta.Insert( item, layer, CLEARANCE_CONSTRAINT, board->m_DRCMaxClearance );
                                        }
                                    }

                                    delta.Build();
                                } ),
                  load );

        // (d) the engine's own scoped run, after the cache reset a commit makes
        std::map<wxString, std::vector<double>> providerSamples;
        std::vector<double>                     scopedSamples;
        std::vector<double>                     cacheSamples;
        int                                     scopedViolations = 0;

        load = readOneMinuteLoad();
        wxLog::AddTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        for( long ii = 0; ii <= repeat; ++ii )
        {
            footprint->Move( ( ii % 2 ) ? -offset : offset );
            board->IncrementTimeStamp();

            DRC_PROFILE_LOG profileLog;

            violationCount = 0;

            PROF_TIMER timer;
            {
                SCOPED_WXLOG_TARGET logOverride( &profileLog );
                engine->RunScopedTests( EDA_UNITS::MM, { footprint }, true );
            }
            timer.Stop();

            if( ii == 0 )
                continue;

            scopedSamples.push_back( timer.msecs() );
            scopedViolations = violationCount.load();

            double providerTotal = 0.0;

            for( const auto& [name, milliseconds] : profileLog.ProviderMs() )
            {
                providerSamples[name].push_back( milliseconds );
                providerTotal += milliseconds;
            }

            cacheSamples.push_back( std::max( 0.0, timer.msecs() - providerTotal ) );
        }

        wxLog::RemoveTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        if( repeat % 2 == 0 )
            footprint->Move( -offset );

        std::printf( "(d) the engine's scoped run of %s, %d violations\n", TO_UTF8( footprint->GetReference() ),
                     scopedViolations );
        printRow( "  RunScopedTests", scopedSamples, load );
        printRow( "  caches (total less the providers)", cacheSamples, load );

        for( const auto& [name, samples] : providerSamples )
            printRow( TO_UTF8( wxS( "  provider " ) + name ), samples, load );

        // (f) the same, with the move made inside an edit, as a commit makes it: the edit brings the copper item
        // tree up to date and keeps the zone fill trees, and the scoped run uses them
        board->IncrementTimeStamp();
        engine->RunScopedTests( EDA_UNITS::MM, { footprint }, true );

        std::map<wxString, std::vector<double>> keptProviderSamples;
        std::map<wxString, std::vector<double>> keptStepSamples;
        std::vector<double>                     editSamples;
        std::vector<double>                     keptSamples;
        std::vector<double>                     keptTotalSamples;
        size_t                                  reindexed = 0;

        load = readOneMinuteLoad();
        wxLog::AddTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        for( long ii = 0; ii <= repeat; ++ii )
        {
            PROF_TIMER editTimer;

            {
                BOARD::DRC_TREES_EDIT edit( board.get() );
                edit.Changed( footprint );
                footprint->Move( ( ii % 2 ) ? -offset : offset );
                board->IncrementTimeStamp();
            }

            editTimer.Stop();

            if( board->m_CopperItemRTreeCache )
                reindexed = board->m_CopperItemRTreeCache->GetLastUpdateReindexCount();

            DRC_PROFILE_LOG profileLog;

            violationCount = 0;

            PROF_TIMER timer;
            {
                SCOPED_WXLOG_TARGET logOverride( &profileLog );
                engine->RunScopedTests( EDA_UNITS::MM, { footprint }, true );
            }
            timer.Stop();

            if( ii == 0 )
                continue;

            editSamples.push_back( editTimer.msecs() );
            keptSamples.push_back( timer.msecs() );
            keptTotalSamples.push_back( editTimer.msecs() + timer.msecs() );
            scopedViolations = violationCount.load();

            for( const auto& [name, milliseconds] : profileLog.ProviderMs() )
                keptProviderSamples[name].push_back( milliseconds );

            for( const auto& [name, milliseconds] : profileLog.ScopedStepMs() )
                keptStepSamples[name].push_back( milliseconds );
        }

        wxLog::RemoveTraceMask( wxT( "KICAD_DRC_PROFILE" ) );

        if( repeat % 2 == 0 )
            footprint->Move( -offset );

        std::printf( "(f) the scoped run of %s on the trees the edit kept, %d violations, %zu owners indexed again\n",
                     TO_UTF8( footprint->GetReference() ), scopedViolations, reindexed );
        printRow( "  the edit's tree update (added to the commit)", editSamples, load );
        printRow( "  RunScopedTests", keptSamples, load );
        printRow( "  both", keptTotalSamples, load );

        for( const auto& [name, samples] : keptStepSamples )
            printRow( TO_UTF8( wxS( "  cache step " ) + name ), samples, load );

        for( const auto& [name, samples] : keptProviderSamples )
            printRow( TO_UTF8( wxS( "  provider " ) + name ), samples, load );
    }

    std::printf( "\nload average at the end: %.2f\n", readOneMinuteLoad() );

    board->SetProject( nullptr );
    board.reset();
    return finish( 0 );
}

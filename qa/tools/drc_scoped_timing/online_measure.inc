// Timings of the on-line check (#340): a whole-board run (g), its cancel latency (h), one footprint's (k), a committed
// move of one footprint with the trees kept and dropped (m), and the interface thread's ratsnest recalculation beside a
// whole-board run (l).

#include <chrono>
#include <cstdint>
#include <numeric>
#include <thread>

#include <thread_pool.h>

#include <drc/drc_online_check.h>

namespace
{

using CLOCK = std::chrono::steady_clock;

double millisecondsBetween( CLOCK::time_point aFrom, CLOCK::time_point aTo )
{
    return std::chrono::duration<double, std::milli>( aTo - aFrom ).count();
}


struct GAP_RECORD
{
    CLOCK::time_point last;
    double            largest = 0.0;
    wxString          lastPhase;     ///< The phase text at the previous call
    wxString          largestBefore; ///< The phase text at the previous call and at the one that ended the largest gap
    int               calls = 0;
};


DRC_ONLINE_RESULT runWholeBoard( BOARD* aBoard, DRC_ENGINE& aEngine, DRC_ONLINE_PROGRESS& aProgress )
{
    DRC_ONLINE_PENDING pending;
    pending.AddWholeBoard();

    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( aBoard->GetDesignSettings() );

    return DRC_ONLINE_CHECK::Collect( aBoard, aEngine, EDA_UNITS::MM, pending, codes, aProgress, nullptr );
}


/// (g) a whole-board on-line run as the tool makes it, with the largest gap between progress calls
void measureWholeBoard( BOARD* aBoard, DRC_ENGINE& aEngine, int aRepeat, const wxFileName& aRules, double& aMedianOut )
{
    for( int cold = 0; cold < 2; ++cold )
    {
        std::vector<double> totals, gaps, tails, firsts;
        std::vector<int>    callCounts;
        size_t              found = 0;
        wxString            worstPhase;
        double              worstGap = 0.0;
        double              load = readOneMinuteLoad();

        for( int ii = 0; ii <= aRepeat; ++ii )
        {
            if( cold )
            {
                // As after the rules editor: the engine reads the rules again and the trees are dropped
                aEngine.InitEngine( aRules );
                aBoard->IncrementTimeStamp();
            }

            DRC_ONLINE_PROGRESS progress;
            GAP_RECORD          gap;
            CLOCK::time_point   start = CLOCK::now();
            double              first = -1.0;

            gap.last = start;

            progress.SetRefreshHandler(
                    [&]()
                    {
                        CLOCK::time_point now = CLOCK::now();
                        double            since = millisecondsBetween( gap.last, now );

                        if( first < 0.0 )
                            first = millisecondsBetween( start, now );

                        if( since > gap.largest )
                        {
                            gap.largest = since;
                            gap.largestBefore = gap.lastPhase + wxS( "  ->  " ) + progress.GetPhaseText();
                        }

                        gap.lastPhase = progress.GetPhaseText();
                        gap.last = now;
                        ++gap.calls;
                    } );

            DRC_ONLINE_RESULT result = runWholeBoard( aBoard, aEngine, progress );
            CLOCK::time_point end = CLOCK::now();

            if( ii == 0 )
                continue;

            found = result.m_newMarkers.size();
            totals.push_back( millisecondsBetween( start, end ) );
            gaps.push_back( gap.largest );
            tails.push_back( millisecondsBetween( gap.last, end ) );
            firsts.push_back( first );
            callCounts.push_back( gap.calls );

            if( gap.largest > worstGap )
            {
                worstGap = gap.largest;
                worstPhase = gap.largestBefore;
            }
        }

        std::printf( "\n(g%d) whole-board on-line run (%s), %zu violations, progress calls %d\n", cold + 1,
                     cold ? "cold: rules read again, trees dropped" : "warm: trees kept", found,
                     callCounts.empty() ? 0 : callCounts.front() );
        printRow( "  Collect, whole board", totals, load );
        printRow( "  largest gap between progress calls", gaps, load );
        printRow( "  start to first progress call", firsts, load );
        printRow( "  last progress call to the end", tails, load );
        std::printf( "  the largest gap, from the phase of one call to the phase of the next: %s\n",
                     TO_UTF8( worstPhase ) );

        if( !cold )
            aMedianOut = summarize( totals ).median;
    }
}


/// (h) the same run on a worker thread, cancelled at spread points: how long the worker takes to let go
void measureCancelLatency( BOARD* aBoard, DRC_ENGINE& aEngine, double aRunMs, int aSamples )
{
    std::vector<double> latencies;
    std::vector<double> cancelledAt;
    double              load = readOneMinuteLoad();
    double              worst = 0.0;
    wxString            worstPhase;

    // Warm the trees, as an editor that has run once has them
    {
        DRC_ONLINE_PROGRESS progress;
        runWholeBoard( aBoard, aEngine, progress );
    }

    for( int ii = 0; ii < aSamples; ++ii )
    {
        DRC_ONLINE_PROGRESS progress;
        std::atomic<bool>   finished = false;
        double              at = aRunMs * ( ii + 0.5 ) / aSamples;

        std::thread worker(
                [&]()
                {
                    runWholeBoard( aBoard, aEngine, progress );
                    finished = true;
                } );

        std::this_thread::sleep_for( std::chrono::microseconds( static_cast<long>( at * 1000.0 ) ) );

        wxString          phase = progress.GetPhaseText();
        CLOCK::time_point cancel = CLOCK::now();
        bool              wasFinished = finished;

        progress.RequestCancel();
        worker.join();

        double latency = millisecondsBetween( cancel, CLOCK::now() );

        if( wasFinished )
            continue;

        latencies.push_back( latency );
        cancelledAt.push_back( at );

        if( latency > worst )
        {
            worst = latency;
            worstPhase = phase;
        }

        std::printf( "    cancel at %8.1f ms in '%s': worker let go in %8.2f ms\n", at, TO_UTF8( phase ), latency );
    }

    std::printf( "\n(h) cancel latency of a whole-board run on a worker thread\n" );
    printRow( "  RequestCancel to join", latencies, load );
    std::printf( "  the worst was in phase: %s\n", TO_UTF8( worstPhase ) );
}


/// (k) the on-line path for one footprint, as Collect runs it, beside the engine call with all track errors
void measureCollectFootprint( BOARD* aBoard, DRC_ENGINE& aEngine, FOOTPRINT* aFootprint, int aRepeat )
{
    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( aBoard->GetDesignSettings() );
    double                  load = readOneMinuteLoad();

    std::vector<double> collectSamples = timeRepeated(
            aRepeat,
            [&]()
            {
                DRC_ONLINE_PENDING pending;
                pending.AddEdit( { aFootprint }, {}, {} );
                DRC_ONLINE_PROGRESS progress;
                DRC_ONLINE_CHECK::Collect( aBoard, aEngine, EDA_UNITS::MM, pending, codes, progress, nullptr );
            } );

    std::vector<double> engineSamples =
            timeRepeated( aRepeat,
                          [&]()
                          {
                              aEngine.RunScopedTests( EDA_UNITS::MM, { aFootprint }, true, codes );
                          } );

    std::printf( "\n(k) %s\n", TO_UTF8( aFootprint->GetReference() ) );
    printRow( "  Collect (all track errors off, as on-line)", collectSamples, load );
    printRow( "  RunScopedTests (all track errors on, as (f))", engineSamples, load );
}


/**
 * (m) one footprint moved as a commit moves it, then the on-line check of it: the move inside a BOARD::DRC_TREES_EDIT,
 * whose end updates the kept copper and zone fill trees from it, then Collect.  In alternating pairs with the same move
 * outside an edit, which drops the trees as every commit did before they were kept, so each pair is taken under the
 * same load.  Each sample is the whole of it: the edit's end and the check.
 */
void measureCommittedMove( BOARD* aBoard, DRC_ENGINE& aEngine, FOOTPRINT* aFootprint, int aRepeat, int aOffset )
{
    std::unordered_set<int> codes = DRC_ONLINE_CHECK::OnlineCodes( aBoard->GetDesignSettings() );
    std::vector<double>     keptSamples;
    std::vector<double>     droppedSamples;
    std::vector<double>     differences;
    const double            load = readOneMinuteLoad();
    int                     step = 0;

    auto collect = [&]()
    {
        DRC_ONLINE_PENDING pending;
        pending.AddEdit( { aFootprint }, {}, {} );
        DRC_ONLINE_PROGRESS progress;
        DRC_ONLINE_CHECK::Collect( aBoard, aEngine, EDA_UNITS::MM, pending, codes, progress, nullptr );
    };

    // Back and forth, so the board is where it started after every pair
    auto moveKept = [&]()
    {
        CLOCK::time_point start = CLOCK::now();

        {
            BOARD::DRC_TREES_EDIT edit( aBoard );
            aFootprint->Move( VECTOR2I( ( step++ % 2 ) ? -aOffset : aOffset, 0 ) );
            edit.Changed( aFootprint );
            aBoard->IncrementTimeStamp();
        }

        collect();
        return millisecondsBetween( start, CLOCK::now() );
    };

    auto moveDropped = [&]()
    {
        CLOCK::time_point start = CLOCK::now();
        aFootprint->Move( VECTOR2I( ( step++ % 2 ) ? -aOffset : aOffset, 0 ) );
        aBoard->IncrementTimeStamp();
        collect();
        return millisecondsBetween( start, CLOCK::now() );
    };

    // A warm-up of each, then the trees built once, so the first kept sample finds a tree to keep
    moveDropped();
    moveKept();
    collect();

    for( int ii = 0; ii < aRepeat; ++ii )
    {
        // Which goes first alternates, so neither always follows the other
        double kept = 0.0;
        double dropped = 0.0;

        if( ii % 2 == 0 )
        {
            kept = moveKept();
            dropped = moveDropped();
            collect(); // the trees again, for the next kept sample
        }
        else
        {
            dropped = moveDropped();
            collect();
            kept = moveKept();
        }

        keptSamples.push_back( kept );
        droppedSamples.push_back( dropped );
        differences.push_back( dropped - kept );
    }

    if( step % 2 )
        aFootprint->Move( VECTOR2I( -aOffset, 0 ) );

    std::printf( "\n(m) %s, %zu pads, moved %d nm as a commit moves it, then Collect\n",
                 TO_UTF8( aFootprint->GetReference() ), aFootprint->Pads().size(), aOffset );
    printRow( "  trees kept (in a DRC_TREES_EDIT)", keptSamples, load );
    printRow( "  trees dropped (outside an edit)", droppedSamples, load );
    printRow( "  dropped less kept, per pair", differences, load );
}

/// Mark every net of @p aFootprint dirty, as a commit that touches it does, and time the interface thread's
/// ratsnest recalculation
double timeRatsnest( BOARD* aBoard, FOOTPRINT* aFootprint )
{
    std::shared_ptr<CONNECTIVITY_DATA> connectivity = aBoard->GetConnectivity();

    for( PAD* pad : aFootprint->Pads() )
        connectivity->MarkItemNetAsDirty( pad );

    PROF_TIMER timer;
    connectivity->RecalculateRatsnest();
    timer.Stop();

    return timer.msecs();
}


/// How long an empty task submitted from the interface thread, at the default priority, waits in the pool
double timePoolProbe()
{
    PROF_TIMER timer;
    GetKiCadThreadPool()
            .submit_task(
                    []()
                    {
                    } )
            .get();
    timer.Stop();

    return timer.msecs();
}


/// (l) the interface thread's ratsnest recalculation (#340, pool priority): with no run beside it, with a whole-board
/// run in flight at the default priority, and with the same run at BS::pr::low. The run is on a second copy of the
/// board with its own engine, as the on-line worker will have it; the timed work is on @p aBoard.
void measureRatsnestUnderLoad( BOARD* aBoard, const wxFileName& aBoardName, const wxFileName& aRules,
                               FOOTPRINT* aFootprint, int aSamples, int aPasses )
{
    std::unique_ptr<BOARD> runBoard = loadBoard( aBoardName, Pgm().GetSettingsManager() );

    if( !runBoard )
        return;

    auto runEngine = std::make_shared<DRC_ENGINE>( runBoard.get(), &runBoard->GetDesignSettings() );
    runBoard->GetDesignSettings().m_DRCEngine = runEngine;
    runEngine->InitEngine( aRules );

    {
        DRC_ONLINE_PROGRESS progress; // warm the run's trees, as an editor that has run once has them
        runWholeBoard( runBoard.get(), *runEngine, progress );
    }

    struct CONDITION
    {
        const char*         label;
        bool                withRun;
        std::int8_t         priority;
        std::vector<double> samples;
        std::vector<double> probes;       ///< An empty pool task's wait before each sample
        int                 inFlight = 0; ///< Samples that began and ended with a run in flight
    };

    std::vector<CONDITION> conditions = { { "no run", false, 0, {}, {} },
                                          { "run in flight at priority 0", true, 0, {}, {} },
                                          { "run in flight at BS::pr::low", true, BS::pr::low, {}, {} } };

    std::printf( "\n(l) RecalculateRatsnest of the %s's %zu pads, on the interface thread\n",
                 TO_UTF8( aFootprint->GetReference() ), aFootprint->Pads().size() );

    for( int pass = 0; pass < aPasses; ++pass )
    {
        for( CONDITION& condition : conditions )
        {
            std::atomic<bool> stop = false;
            std::atomic<bool> inFlight = false;
            std::thread       worker;

            if( condition.withRun )
            {
                runEngine->SetPoolPriority( condition.priority );

                worker = std::thread(
                        [&]()
                        {
                            while( !stop )
                            {
                                DRC_ONLINE_PROGRESS progress;
                                inFlight = true;
                                runWholeBoard( runBoard.get(), *runEngine, progress );
                                inFlight = false;
                            }
                        } );

                // Let the run reach its parallel phases
                std::this_thread::sleep_for( std::chrono::milliseconds( 400 ) );
            }

            timeRatsnest( aBoard, aFootprint ); // warm-up

            for( int ii = 0; ii < aSamples; ++ii )
            {
                bool before = inFlight;
                condition.probes.push_back( timePoolProbe() );
                condition.samples.push_back( timeRatsnest( aBoard, aFootprint ) );

                if( before && inFlight )
                    ++condition.inFlight;

                // Spread the samples over the run's length
                std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
            }

            stop = true;

            if( worker.joinable() )
                worker.join(); // the run in flight ends by itself

            runEngine->SetPoolPriority( 0 );
        }
    }

    double load = readOneMinuteLoad();

    auto mean = []( const std::vector<double>& aValues )
    {
        return std::accumulate( aValues.begin(), aValues.end(), 0.0 ) / std::max<size_t>( 1, aValues.size() );
    };

    for( const CONDITION& condition : conditions )
    {
        std::string label = std::string( "  " ) + condition.label;
        printRow( label.c_str(), condition.samples, load );
        printRow( "    an empty pool task's wait", condition.probes, load );
        std::printf( "%-52s mean %10.2f ms; samples with the run in flight at both ends: %d of %zu\n", "",
                     mean( condition.samples ), condition.inFlight, condition.samples.size() );
    }

    for( size_t ii = 1; ii < conditions.size(); ++ii )
    {
        const std::vector<double>& with = conditions[ii].samples;
        const std::vector<double>& without = conditions[0].samples;

        std::printf( "  difference, %s, against no run: median %+.2f ms, mean %+.2f ms, p95 %+.2f ms\n",
                     conditions[ii].label, summarize( with ).median - summarize( without ).median,
                     mean( with ) - mean( without ),
                     summarize( with ).percentile95 - summarize( without ).percentile95 );
    }
}

} // namespace

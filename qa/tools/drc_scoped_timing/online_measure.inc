// Timings of the on-line check (#340): a whole-board run (g), its cancel latency (h), and one footprint's (k).

#include <chrono>
#include <thread>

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

} // namespace

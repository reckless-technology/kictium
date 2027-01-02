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
 * R4 (#518): Ctrl+click finds a way round. ROUTER::Finish lays the route to its target in a few ways (the mode in
 * force and Walk around, each in both postures), fixes the shortest that reaches it, and otherwise leaves the route as
 * it was and says why.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <set>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <netclass.h>
#include <project/net_settings.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <router/pns_conflict_mode.h>
#include <router/pns_diff_pair_placer.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_heads_up_model.h>

namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The router's interface as the tests have it, with net codes as the editor's interface gives them: the target of a
/// finish is found by net, and the base interface gives none
class NET_CODE_IFACE : public PNS_KICAD_IFACE_BASE
{
public:
    int GetNetCode( PNS::NET_HANDLE aNet ) const override
    {
        return aNet ? static_cast<NETINFO_ITEM*>( aNet )->GetNetCode() : -1;
    }

    /// Each commit is a change to the board, and a step of its undo
    void Commit() override { m_commits++; }

    int m_commits = 0;
};


struct FINISH_FIXTURE
{
    FINISH_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        m_net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( m_net );
        m_other = new NETINFO_ITEM( &m_board, wxT( "OTHER" ), 2 );
        m_board.Add( m_other );

        m_start = addPad( m_net, VECTOR2I( mm( 5 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );

        // No way is left untried and no step taken back for want of time, however busy the machine is
        m_settings.Store();
        m_settings.Set( "shove_time_limit", 1000000 );
        m_settings.Load();
        m_router.SetFinishTimeLimit( std::chrono::minutes( 10 ) );
    }

    PAD* addPad( NETINFO_ITEM* aNet, const VECTOR2I& aPosition, const VECTOR2I& aSize, PCB_LAYER_ID aLayer )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, aSize );
        pad->SetLayerSet( aLayer == F_Cu ? PAD::SMDMask() : LSET( { B_Cu, B_Mask, B_Paste } ) );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        return pad;
    }

    /// Start the route at the start pad in the conflict mode, and lay it a little way towards the target
    void startRoute( PNS::CONFLICT_MODE aMode = PNS::CONFLICT_MODE::SHOVE, bool aIsMoved = true )
    {
        m_board.BuildConnectivity();
        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_start );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        m_iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, m_start->GetPosition() ) );
        sizes.SetTrackWidth( mm( 0.25 ) );
        sizes.SetClearance( mm( 0.2 ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE(
                m_router.StartRouting( m_start->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );

        if( aIsMoved )
            m_router.Move( VECTOR2I( mm( 8 ), mm( 10 ) ), nullptr );
    }

    /// Ctrl+click: the router's attempt to finish, timed
    bool finish()
    {
        const auto started = std::chrono::steady_clock::now();
        const bool isFinished = m_router.Finish();
        const auto took = std::chrono::steady_clock::now() - started;

        m_milliseconds = std::chrono::duration<double, std::milli>( took ).count();

        // The router tool commits the route once its loop has ended on a finish
        if( isFinished && m_router.RoutingInProgress() )
            m_router.CommitRouting();

        BOOST_TEST_MESSAGE( "the attempt took " << m_milliseconds << " ms; " << ( isFinished ? "finished" : "refused" )
                                                << ( isFinished ? "" : ": " ) << m_router.FailureReason() );
        return isFinished;
    }

    /// The net's copper in the router's world now: whether it reaches the target, and whether any of it collides
    void checkRoutedLegallyTo( const PAD* aTarget )
    {
        BOOST_CHECK( !m_router.RoutingInProgress() );

        // The committed route is in the router's world (this interface writes nothing to the board)
        bool                 isAtTarget = false;
        int                  segments = 0;
        std::set<PNS::ITEM*> items;

        m_router.GetWorld()->AllItemsInNet( m_net, items );

        for( PNS::ITEM* item : items )
        {
            if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
            {
                segments++;
                isAtTarget |= segment->Seg().A == aTarget->GetPosition() || segment->Seg().B == aTarget->GetPosition();
                BOOST_CHECK_MESSAGE( !m_router.GetWorld()->CheckColliding( segment ),
                                     "the route's segment collides with another net" );
            }
        }

        BOOST_CHECK_GT( segments, 0 );
        BOOST_CHECK( isAtTarget );
    }

    /// The two nets of a pair from (5, 40) to (30, 40), half a millimeter apart; the pads it starts from
    std::vector<PAD*> addPairPads()
    {
        std::vector<PAD*> pads;

        for( int side = 0; side < 2; side++ )
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, side ? wxT( "D_N" ) : wxT( "D_P" ), 3 + side );
            m_board.Add( net );
            pads.push_back(
                    addPad( net, VECTOR2I( mm( 5 ), mm( 40 + 0.5 * side ) ), VECTOR2I( mm( 0.3 ), mm( 0.3 ) ), F_Cu ) );
            m_pairTargets.push_back( addPad( net, VECTOR2I( mm( 30 ), mm( 40 + 0.5 * side ) ),
                                             VECTOR2I( mm( 0.3 ), mm( 0.3 ) ), F_Cu ) );
        }

        return pads;
    }

    /// Start the pair at its pads in the conflict mode, and lay it a little way towards the targets
    void startPair( const PAD* aStart, PNS::CONFLICT_MODE aMode, int aGap = mm( 0.3 ) )
    {
        m_board.BuildConnectivity();
        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );

        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
        m_router.SetMode( PNS::PNS_MODE_ROUTE_DIFF_PAIR );

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( aStart );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetDiffPairWidth( mm( 0.2 ) );
        sizes.SetDiffPairGap( aGap );
        sizes.SetTrackWidth( mm( 0.2 ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE_MESSAGE(
                m_router.StartRouting( aStart->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ),
                m_router.FailureReason() );
        m_router.Move( VECTOR2I( mm( 9 ), mm( 40.25 ) ), nullptr );
    }

    /// Where the other net's tracks lie in a node, as pairs of ends in order
    std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>> otherTracks( PNS::NODE* aNode ) const
    {
        std::vector<std::pair<std::pair<int, int>, std::pair<int, int>>> tracks;
        std::set<PNS::ITEM*>                                             items;

        aNode->AllItemsInNet( m_other, items, PNS::ITEM::SEGMENT_T );

        for( PNS::ITEM* item : items )
        {
            const SEG seg = static_cast<const PNS::SEGMENT*>( item )->Seg();
            tracks.push_back( std::minmax( std::pair( seg.A.x, seg.A.y ), std::pair( seg.B.x, seg.B.y ) ) );
        }

        std::sort( tracks.begin(), tracks.end() );
        return tracks;
    }

    /// A track of the other net between two pads of its own, with a V which dips into the way to (35, 10)
    void addShovableTrack()
    {
        const std::vector<VECTOR2I> points = { { mm( 12 ), mm( 7 ) },
                                               { mm( 17 ), mm( 7 ) },
                                               { mm( 20 ), mm( 10 ) },
                                               { mm( 23 ), mm( 7 ) },
                                               { mm( 28 ), mm( 7 ) } };

        addPad( m_other, points.front(), VECTOR2I( mm( 0.5 ), mm( 0.5 ) ), F_Cu );
        addPad( m_other, points.back(), VECTOR2I( mm( 0.5 ), mm( 0.5 ) ), F_Cu );

        for( size_t ii = 1; ii < points.size(); ii++ )
        {
            PCB_TRACK* track = new PCB_TRACK( &m_board );
            track->SetStart( points[ii - 1] );
            track->SetEnd( points[ii] );
            track->SetWidth( mm( 0.25 ) );
            track->SetLayer( F_Cu );
            track->SetNet( m_other );
            m_board.Add( track );
        }
    }

    std::vector<PAD*>     m_pairTargets;
    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    PNS::ROUTING_SETTINGS m_settings;
    NET_CODE_IFACE        m_iface;
    PNS::ROUTER           m_router;
    NETINFO_ITEM*         m_net = nullptr;
    NETINFO_ITEM*         m_other = nullptr;
    PAD*                  m_start = nullptr;
    double                m_milliseconds = 0;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsFinishWayRound, FINISH_FIXTURE )


BOOST_AUTO_TEST_CASE( ATargetBehindOneObstacle )
{
    const PAD* target = addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );
    addPad( m_other, VECTOR2I( mm( 20 ), mm( 10 ) ), VECTOR2I( mm( 4 ), mm( 4 ) ), F_Cu );

    // In every mode: Ctrl+click finds the way round whatever the mode in force
    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_INFO( "mode " << static_cast<int>( mode ) );
        startRoute( mode );
        BOOST_REQUIRE( finish() );

        // Shove and Walk around reach it in their own mode, so no other way is tried
        if( mode == PNS::CONFLICT_MODE::SHOVE || mode == PNS::CONFLICT_MODE::WALK_AROUND )
            BOOST_CHECK_LE( m_router.FinishWaysLaid(), 3 ); // its two postures, and one laid again to be fixed

        checkRoutedLegallyTo( target );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( ATargetBehindTwoObstacles )
{
    const PAD* target = addPad( m_net, VECTOR2I( mm( 40 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );
    addPad( m_other, VECTOR2I( mm( 18 ), mm( 9 ) ), VECTOR2I( mm( 4 ), mm( 6 ) ), F_Cu );
    addPad( m_other, VECTOR2I( mm( 28 ), mm( 11 ) ), VECTOR2I( mm( 4 ), mm( 6 ) ), F_Cu );

    // In every mode: Ctrl+click finds the way round whatever the mode in force
    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_INFO( "mode " << static_cast<int>( mode ) );
        startRoute( mode );
        BOOST_REQUIRE( finish() );
        checkRoutedLegallyTo( target );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( ATargetOnTheFarSideOfAPadRow )
{
    const PAD* target = addPad( m_net, VECTOR2I( mm( 30 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );

    // A row of pads across the way, one of another net every 1.27 mm, too close for a track between them
    for( int pin = -6; pin <= 6; pin++ )
        addPad( m_other, VECTOR2I( mm( 18 ), mm( 10 + 1.27 * pin ) ), VECTOR2I( mm( 1 ), mm( 1 ) ), F_Cu );

    // In every mode: Ctrl+click finds the way round whatever the mode in force
    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_INFO( "mode " << static_cast<int>( mode ) );
        startRoute( mode );
        BOOST_REQUIRE( finish() );
        checkRoutedLegallyTo( target );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( ATargetInAPocketOpenOnTheFarSide )
{
    // The target inside a C of pads of another net, open away from the route: it is reached only from beyond it
    const PAD* target = addPad( m_net, VECTOR2I( mm( 30 ), mm( 10 ) ), VECTOR2I( mm( 1 ), mm( 1 ) ), F_Cu );

    addPad( m_other, VECTOR2I( mm( 27 ), mm( 10 ) ), VECTOR2I( mm( 1 ), mm( 9 ) ), F_Cu );   // the back of the C
    addPad( m_other, VECTOR2I( mm( 30.5 ), mm( 6 ) ), VECTOR2I( mm( 8 ), mm( 1 ) ), F_Cu );  // its upper arm
    addPad( m_other, VECTOR2I( mm( 30.5 ), mm( 14 ) ), VECTOR2I( mm( 8 ), mm( 1 ) ), F_Cu ); // its lower arm

    // In every mode: Ctrl+click finds the way round whatever the mode in force
    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_INFO( "mode " << static_cast<int>( mode ) );
        startRoute( mode );
        BOOST_REQUIRE( finish() );
        checkRoutedLegallyTo( target );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( ARefusedFixGoesOnToTheNextWay )
{
    const PAD* target = addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );
    addShovableTrack();

    startRoute();

    // Every way in Shove is refused at its fix, after it has reached the target and pushed the other net's track
    int refusals = 0;
    m_router.SetFinishFixFilter(
            [&]()
            {
                const bool isRefused = m_settings.Mode() == PNS::RM_Shove;
                refusals += isRefused ? 1 : 0;
                return !isRefused;
            } );

    const auto before = otherTracks( m_router.GetWorld() );

    BOOST_REQUIRE( finish() );
    BOOST_CHECK_GT( refusals, 0 );
    checkRoutedLegallyTo( target );

    // What the refused ways pushed is not in what was committed: Walk around pushes nothing
    BOOST_CHECK( otherTracks( m_router.GetWorld() ) == before );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
    BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == PNS::CONFLICT_MODE::SHOVE );
}


BOOST_AUTO_TEST_CASE( EveryFixRefusedLeavesNothingBehind )
{
    addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );
    addShovableTrack();

    startRoute();

    int asked = 0;
    m_router.SetFinishFixFilter(
            [&]()
            {
                asked++;
                return false;
            } );

    const VECTOR2I wasAt = m_router.Placer()->CurrentEnd();
    const auto     before = otherTracks( m_router.GetWorld() );

    BOOST_CHECK( !finish() );
    BOOST_CHECK_GT( asked, 1 ); // both postures of each mode which reached
    BOOST_CHECK( m_router.RoutingInProgress() );
    BOOST_CHECK( m_router.Placer()->CurrentEnd() == wasAt );
    BOOST_CHECK( otherTracks( m_router.Placer()->CurrentNode( false ) ) == before );
    BOOST_CHECK( otherTracks( m_router.GetWorld() ) == before );
    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
    BOOST_CHECK( m_router.FailureReason() == PNS::ROUTER::FinishRefusal( PNS::ROUTER::FINISH_REFUSAL::NOT_FIXED ) );
}


/// A Ctrl+click before the route has moved: the first push of the first way tried must not stay either
BOOST_AUTO_TEST_CASE( AFixRefusedBeforeTheRouteMovedLeavesNothingBehind )
{
    addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );
    addShovableTrack();

    startRoute( PNS::CONFLICT_MODE::SHOVE, false );
    m_router.SetFinishFixFilter(
            []()
            {
                return false;
            } );

    const auto before = otherTracks( m_router.GetWorld() );

    BOOST_CHECK( !finish() );
    BOOST_CHECK( otherTracks( m_router.Placer()->CurrentNode( false ) ) == before );
    BOOST_CHECK( otherTracks( m_router.GetWorld() ) == before );
}


BOOST_AUTO_TEST_CASE( ATargetOnAnotherLayerIsRefusedAndTheRouteLeftAsItWas )
{
    addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), B_Cu );

    startRoute();

    const VECTOR2I before = m_router.Placer()->CurrentEnd();
    const int      layer = m_router.GetCurrentLayer();

    BOOST_CHECK( !finish() );
    BOOST_CHECK( m_router.RoutingInProgress() );
    BOOST_CHECK( m_router.Placer()->CurrentEnd() == before );
    BOOST_CHECK_EQUAL( m_router.GetCurrentLayer(), layer );
    BOOST_CHECK( m_router.FailureReason() == PNS::ROUTER::FinishRefusal( PNS::ROUTER::FINISH_REFUSAL::OTHER_LAYER ) );
}


BOOST_AUTO_TEST_CASE( NoWayLeavesTheRouteAsItWasAndSaysWhy )
{
    // The target walled in by pads of another net on every side
    addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), VECTOR2I( mm( 1.5 ), mm( 1.5 ) ), F_Cu );

    for( int side = 0; side < 4; side++ )
    {
        const VECTOR2I offset = side < 2 ? VECTOR2I( mm( side ? 3 : -3 ), 0 ) : VECTOR2I( 0, mm( side == 2 ? 3 : -3 ) );
        const VECTOR2I size = side < 2 ? VECTOR2I( mm( 1 ), mm( 8 ) ) : VECTOR2I( mm( 8 ), mm( 1 ) );
        addPad( m_other, VECTOR2I( mm( 35 ), mm( 10 ) ) + offset, size, F_Cu );
    }

    startRoute();

    const VECTOR2I      before = m_router.Placer()->CurrentEnd();
    const PNS::PNS_MODE mode = m_settings.Mode();

    BOOST_CHECK( !finish() );
    BOOST_CHECK( m_router.RoutingInProgress() );
    BOOST_CHECK( m_router.Placer()->CurrentEnd() == before );
    BOOST_CHECK( m_settings.Mode() == mode );
    BOOST_CHECK( !m_router.FailureReason().IsEmpty() );
}


BOOST_AUTO_TEST_SUITE_END()


BOOST_FIXTURE_TEST_SUITE( PnsFinishWayRoundPair, FINISH_FIXTURE )


BOOST_AUTO_TEST_CASE( APairFinishesBehindAnObstacleAndARefusalKeepsItsPosture )
{
    std::vector<PAD*> starts;

    for( int side = 0; side < 2; side++ )
    {
        NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, side ? wxT( "D_N" ) : wxT( "D_P" ), 3 + side );
        m_board.Add( net );
        starts.push_back(
                addPad( net, VECTOR2I( mm( 5 ), mm( 40 + 0.5 * side ) ), VECTOR2I( mm( 0.3 ), mm( 0.3 ) ), F_Cu ) );
        addPad( net, VECTOR2I( mm( 30 ), mm( 40 + 0.5 * side ) ), VECTOR2I( mm( 0.3 ), mm( 0.3 ) ), F_Cu );
    }

    addPad( m_other, VECTOR2I( mm( 17 ), mm( 40.25 ) ), VECTOR2I( mm( 3 ), mm( 3 ) ), F_Cu );

    auto startPair = [&]()
    {
        m_board.BuildConnectivity();
        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );

        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, PNS::CONFLICT_MODE::SHOVE );
        m_router.LoadSettings( &m_settings );
        m_router.ClearWorld();
        m_router.SyncWorld();
        m_router.SetMode( PNS::PNS_MODE_ROUTE_DIFF_PAIR );

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( starts[0] );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetDiffPairWidth( mm( 0.2 ) );
        sizes.SetDiffPairGap( mm( 0.3 ) );
        sizes.SetTrackWidth( mm( 0.2 ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE_MESSAGE(
                m_router.StartRouting( starts[0]->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ),
                m_router.FailureReason() );
        m_router.Move( VECTOR2I( mm( 9 ), mm( 40.25 ) ), nullptr );
    };

    // Behind the obstacle: finished. A pair's finish takes about 200 ms; a sanitizer slows it past the router's step
    // time limit, which takes each step back, so there only the run of it is checked, by the sanitizer
    startPair();
#if !defined( KICAD_SANITIZE_THREADS ) && !defined( KICAD_SANITIZE_ADDRESS )
    BOOST_CHECK( finish() );
#else
    finish();
#endif

    // Walled in on the far side as well: refused, the pair's posture as it was
    for( int side = 0; side < 2; side++ )
    {
        addPad( m_other, VECTOR2I( mm( 30 + ( side ? 2 : -2 ) ), mm( 40.25 ) ), VECTOR2I( mm( 1 ), mm( 6 ) ), F_Cu );
        addPad( m_other, VECTOR2I( mm( 30 ), mm( 40.25 + ( side ? 2.5 : -2.5 ) ) ), VECTOR2I( mm( 5 ), mm( 1 ) ),
                F_Cu );
    }

    startPair();

    PNS::DIFF_PAIR_PLACER* placer = dynamic_cast<PNS::DIFF_PAIR_PLACER*>( m_router.Placer() );
    BOOST_REQUIRE( placer );

    const bool isDiagonal = placer->IsStartDiagonal();

    BOOST_CHECK( !finish() );
    BOOST_CHECK( m_router.RoutingInProgress() );
    BOOST_CHECK_EQUAL( placer->IsStartDiagonal(), isDiagonal );
    BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == PNS::CONFLICT_MODE::SHOVE );
}


BOOST_AUTO_TEST_SUITE_END()


BOOST_FIXTURE_TEST_SUITE( PnsFinishWayRoundPairModes, FINISH_FIXTURE )


BOOST_AUTO_TEST_CASE( APairGoesRoundALockedTrackInEveryMode )
{
    const std::vector<PAD*> starts = addPairPads();

    PCB_TRACK* wall = new PCB_TRACK( &m_board );
    wall->SetStart( VECTOR2I( mm( 20.5 ), mm( 37.75 ) ) );
    wall->SetEnd( VECTOR2I( mm( 23 ), mm( 41.25 ) ) );
    wall->SetWidth( mm( 0.25 ) );
    wall->SetLayer( F_Cu );
    wall->SetNet( m_other );
    wall->SetLocked( true );
    m_board.Add( wall );

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );

#if !defined( KICAD_SANITIZE_THREADS ) && !defined( KICAD_SANITIZE_ADDRESS )
            BOOST_REQUIRE( finish() );

            for( const PAD* target : m_pairTargets )
            {
                std::set<PNS::ITEM*> items;
                bool                 isAtTarget = false;

                m_router.GetWorld()->AllItemsInNet( target->GetNet(), items, PNS::ITEM::SEGMENT_T );

                for( PNS::ITEM* item : items )
                {
                    const SEG seg = static_cast<const PNS::SEGMENT*>( item )->Seg();
                    isAtTarget |= seg.A == target->GetPosition() || seg.B == target->GetPosition();
                    BOOST_CHECK( !m_router.GetWorld()->CheckColliding( item ) );
                }

                BOOST_CHECK( isAtTarget );
            }
#else
            finish();
#endif
        }
    }
}


BOOST_AUTO_TEST_CASE( APairWalledInIsRefusedOnlyAfterEveryWay )
{
    const std::vector<PAD*> starts = addPairPads();

    for( int side = 0; side < 2; side++ )
    {
        addPad( m_other, VECTOR2I( mm( 30 + ( side ? 2 : -2 ) ), mm( 40.25 ) ), VECTOR2I( mm( 1 ), mm( 6 ) ), F_Cu );
        addPad( m_other, VECTOR2I( mm( 30 ), mm( 40.25 + ( side ? 2.5 : -2.5 ) ) ), VECTOR2I( mm( 5 ), mm( 1 ) ),
                F_Cu );
    }

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );

            const VECTOR2I wasAt = m_router.Placer()->CurrentEnd();

            BOOST_CHECK( !finish() );

            // The two postures of Walk around, and of Shove or of Highlight and Stop's own mode before it
            const bool isOwnWayTried =
                    m_settings.Mode() != PNS::RM_Walkaround && m_settings.Mode() != PNS::RM_MarkObstacles;

            BOOST_CHECK_EQUAL( m_router.FinishWaysLaid(), isOwnWayTried ? 4 : 2 );
            BOOST_CHECK( m_router.RoutingInProgress() );
            BOOST_CHECK( m_router.Placer()->CurrentEnd() == wasAt );
            BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()


// No pair is fixed with a short, by Ctrl+click or by a plain click (#1352)
BOOST_FIXTURE_TEST_SUITE( PnsPairNoShort, FINISH_FIXTURE )


static void addTrack( FINISH_FIXTURE& aFixture, NETINFO_ITEM* aNet, const VECTOR2I& aFrom, const VECTOR2I& aTo,
                      PCB_LAYER_ID aLayer, bool aIsLocked )
{
    PCB_TRACK* track = new PCB_TRACK( &aFixture.m_board );
    track->SetStart( aFrom );
    track->SetEnd( aTo );
    track->SetWidth( mm( 0.25 ) );
    track->SetLayer( aLayer );
    track->SetNet( aNet );
    track->SetLocked( aIsLocked );
    aFixture.m_board.Add( track );
}


/// How many of the pair's tracks and vias on the board as routed collide with something
static int pairShorts( FINISH_FIXTURE& aFixture )
{
    int shorts = 0;

    for( const PAD* target : aFixture.m_pairTargets )
    {
        std::set<PNS::ITEM*> items;
        aFixture.m_router.GetWorld()->AllItemsInNet( target->GetNet(), items, PNS::ITEM::SEGMENT_T | PNS::ITEM::VIA_T );

        for( PNS::ITEM* item : items )
        {
            if( aFixture.m_router.GetWorld()->CheckColliding( item ) )
                shorts++;
        }
    }

    return shorts;
}


/// A plain click at @a aPosition on @a aPad, or on nothing
static void click( FINISH_FIXTURE& aFixture, const VECTOR2I& aPosition, const PAD* aPad )
{
    PNS::ITEM* item = aPad ? aFixture.m_router.GetWorld()->FindItemByParent( aPad ) : nullptr;

    aFixture.m_router.Move( aPosition, item );
    aFixture.m_router.FixRoute( aPosition, item, false, false );
}


/// A locked track beside the targets, which in Shove pushes the two tracks of the pair into each other
BOOST_AUTO_TEST_CASE( TheTracksOfAPairAreNotFixedInEachOther )
{
    const std::vector<PAD*> starts = addPairPads();

    addTrack( *this, m_other, VECTOR2I( mm( 25.5 ), mm( 33.75 ) ), VECTOR2I( mm( 27 ), mm( 40.25 ) ), F_Cu, true );

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_CONTEXT( "Ctrl+click, mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );
            m_iface.m_commits = 0;

            // A way round exists, which Walk around finds: Shove's own way is refused and that one taken
            BOOST_CHECK( finish() );
            BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
            BOOST_CHECK_EQUAL( pairShorts( *this ), 0 );
        }

        BOOST_TEST_CONTEXT( "plain click, mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );
            m_iface.m_commits = 0;
            click( *this, m_pairTargets[0]->GetPosition(), m_pairTargets[0] );

            // Where the setting allows violations, the click fixes what it is shown
            if( mode == PNS::CONFLICT_MODE::IGNORE_OBSTACLES )
                BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
            else
                BOOST_CHECK_EQUAL( pairShorts( *this ), 0 );

            if( mode == PNS::CONFLICT_MODE::SHOVE )
                BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
        }
    }
}


/// A track of the pair's negative net across the way of its positive one, which no mode may lay the pair through
BOOST_AUTO_TEST_CASE( APairIsNotFixedThroughItsOtherNet )
{
    const std::vector<PAD*> starts = addPairPads();

    addTrack( *this, starts[1]->GetNet(), VECTOR2I( mm( 20 ), mm( 38 ) ), VECTOR2I( mm( 20 ), mm( 40.25 ) ), F_Cu,
              false );

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );
            m_iface.m_commits = 0;

            BOOST_CHECK( !finish() );
            BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );

            click( *this, m_pairTargets[0]->GetPosition(), m_pairTargets[0] );

            // Where the setting allows violations, the click fixes what it did before
            BOOST_CHECK_EQUAL( m_iface.m_commits, mode == PNS::CONFLICT_MODE::IGNORE_OBSTACLES ? 1 : 0 );
        }
    }
}


/// The pair's vias are on the other layer too, where a track of either of its nets is as much in the way
BOOST_AUTO_TEST_CASE( APairsViaIsNotFixedOnItsOtherNet )
{
    const std::vector<PAD*> starts = addPairPads();
    const VECTOR2I          viaPlace( mm( 20 ), mm( 40.25 ) );

    for( bool isBlocked : { false, true } )
    {
        if( isBlocked )
        {
            addTrack( *this, starts[1]->GetNet(), VECTOR2I( mm( 20 ), mm( 38 ) ), viaPlace, B_Cu, false );
        }

        for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
        {
            BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) << " blocked " << isBlocked )
            {
                startPair( starts[0], mode );
                m_iface.m_commits = 0;
                m_router.ToggleViaPlacement();
                click( *this, viaPlace, nullptr );

                // Clear of other copper it is fixed, and on the track below only where violations are allowed
                if( !isBlocked || mode == PNS::CONFLICT_MODE::IGNORE_OBSTACLES )
                    BOOST_CHECK_EQUAL( m_iface.m_commits, 1 );
                else
                    BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
            }
        }
    }
}


/// A click refused for a collision says so, both kinds of click, and says nothing once the route has moved on
BOOST_AUTO_TEST_CASE( ARefusedClickSaysWhy )
{
    const std::vector<PAD*> starts = addPairPads();

    addTrack( *this, starts[1]->GetNet(), VECTOR2I( mm( 20 ), mm( 38 ) ), VECTOR2I( mm( 20 ), mm( 40.25 ) ), F_Cu,
              false );

    // Only Highlight collisions allows violations, and so has nothing to say
    for( PNS::CONFLICT_MODE mode : { PNS::CONFLICT_MODE::WALK_AROUND, PNS::CONFLICT_MODE::STOP } )
    {
        BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode );

            click( *this, m_pairTargets[0]->GetPosition(), m_pairTargets[0] );
            BOOST_CHECK( m_router.FixRefusal() == PNS::DIFF_PAIR_PLACER::CollisionRefusal() );

            // Short of the track in the way
            m_router.Move( VECTOR2I( mm( 12 ), mm( 40.25 ) ), nullptr );
            BOOST_CHECK( m_router.FixRefusal().IsEmpty() );

            BOOST_CHECK( !finish() );
            BOOST_CHECK( m_router.FailureReason() == PNS::DIFF_PAIR_PLACER::CollisionRefusal() );
        }
    }
}


/// A gap below what the rules ask between the pair's nets, as a custom one may be, is named as the reason
BOOST_AUTO_TEST_CASE( AGapBelowTheClearanceIsSaid )
{
    const std::vector<PAD*> starts = addPairPads();

    // The other tests have no rules, and so no clearance for a gap to be below
    BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

    if( !bds.m_NetSettings )
        bds.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

    bds.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );
    bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
    bds.m_DRCEngine->InitEngine( wxFileName() );

    for( PNS::CONFLICT_MODE mode :
         { PNS::CONFLICT_MODE::WALK_AROUND, PNS::CONFLICT_MODE::SHOVE, PNS::CONFLICT_MODE::STOP } )
    {
        BOOST_TEST_CONTEXT( "mode " << static_cast<int>( mode ) )
        {
            startPair( starts[0], mode, mm( 0.1 ) );
            m_iface.m_commits = 0;

            click( *this, m_pairTargets[0]->GetPosition(), m_pairTargets[0] );
            BOOST_CHECK_EQUAL( m_iface.m_commits, 0 );
            BOOST_CHECK( m_router.FixRefusal() == PNS::DIFF_PAIR_PLACER::GapRefusal() );

            BOOST_CHECK( !finish() );
            BOOST_CHECK( m_router.FailureReason() == PNS::DIFF_PAIR_PLACER::GapRefusal() );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()


BOOST_AUTO_TEST_SUITE( HeadsUpFinishNotice )


/// Every reason a refused Ctrl+click can give fits one row of the routing line, so it is never cut
BOOST_AUTO_TEST_CASE( EveryRefusalFitsARow )
{
    using WHY = PNS::ROUTER::FINISH_REFUSAL;

    for( WHY why : { WHY::NO_TARGET, WHY::OTHER_LAYER, WHY::NO_WAY, WHY::OUT_OF_TIME, WHY::NOT_FIXED } )
    {
        const wxString reason = PNS::ROUTER::FinishRefusal( why );

        BOOST_TEST_INFO( reason );
        BOOST_CHECK( !reason.IsEmpty() );
        BOOST_CHECK_LE( static_cast<int>( reason.length() ), HEADS_UP_ROUTE_ROW_CHARACTERS );
        BOOST_CHECK_EQUAL( WrapAtParts( reason, HEADS_UP_ROUTE_ROW_CHARACTERS ).size(), 1u );
    }

    for( const wxString& reason : { PNS::DIFF_PAIR_PLACER::GapRefusal(), PNS::DIFF_PAIR_PLACER::CollisionRefusal() } )
    {
        BOOST_TEST_INFO( reason );
        BOOST_CHECK_LE( static_cast<int>( reason.length() ), HEADS_UP_ROUTE_ROW_CHARACTERS );
        BOOST_CHECK_EQUAL( WrapAtParts( reason, HEADS_UP_ROUTE_ROW_CHARACTERS ).size(), 1u );
    }
}


/// A refusal is said on the routing line while the display is shown, else in the info bar: always one, never both
BOOST_AUTO_TEST_CASE( ARefusalIsSaidInExactlyOnePlace )
{
    const wxString reason = PNS::ROUTER::FinishRefusal( PNS::ROUTER::FINISH_REFUSAL::NO_WAY );

    const FINISH_REFUSAL_SAYING shown = SayFinishRefusal( reason, true );
    BOOST_CHECK( shown.routeNotice == reason );
    BOOST_CHECK( shown.infoBar.IsEmpty() );

    const FINISH_REFUSAL_SAYING hidden = SayFinishRefusal( reason, false );
    BOOST_CHECK( hidden.routeNotice.IsEmpty() );
    BOOST_CHECK( hidden.infoBar == reason );
}


/// The routing line says why a Ctrl+click did not finish, below the lengths, and nothing when there is no notice
BOOST_AUTO_TEST_CASE( TheRoutingLineSaysWhyAFinishWasRefused )
{
    HEADS_UP_ROUTE route;
    route.netName = wxT( "SIG" );

    const size_t rowsWithout = BuildHeadsUpRouteLines( route, EDA_UNITS::MM ).size();

    route.notice = wxT( "No legal way to the target on this layer was found." );

    const std::vector<wxString> rows = BuildHeadsUpRouteLines( route, EDA_UNITS::MM );

    BOOST_CHECK_EQUAL( rows.size(), rowsWithout + 1 );
    BOOST_CHECK( rows.back() == route.notice );
}


BOOST_AUTO_TEST_SUITE_END()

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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_utils/board_test_utils.h>
#include <settings/settings_manager.h>

#include <router/pns_diff_pair.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_meander.h>
#include <router/pns_meander_placer_base.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>
#include <router/pns_topology.h>
#include <router/pns_via.h>

#include <memory>


struct DIFF_PAIR_TUNING_WIDTH_FIXTURE
{
    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_board;
};


static void checkLineUsesOnlyTrackWidth( const PNS::LINE& aLine )
{
    BOOST_REQUIRE_GT( aLine.LinkCount(), 0 );

    const int lineWidth = aLine.Width();

    for( const PNS::LINKED_ITEM* link : aLine.Links() )
    {
        BOOST_CHECK_EQUAL( link->Width(), lineWidth );
    }
}


BOOST_FIXTURE_TEST_CASE( DiffPairTuningStopsAtTrackWidthChanges, DIFF_PAIR_TUNING_WIDTH_FIXTURE )
{
    KI_TEST::LoadBoard( m_settingsManager, "issue23550/issue23550", m_board );
    BOOST_REQUIRE( m_board );

    PCB_TRACK& startTrack = static_cast<PCB_TRACK&>( KI_TEST::RequireBoardItemWithTypeAndId(
            *m_board, PCB_TRACE_T, KIID( "5ca809fb-b7f4-4a3c-b239-272a2b12320f" ) ) );

    PNS_KICAD_IFACE_BASE iface;
    PNS::ROUTER          router;
    iface.SetBoard( m_board.get() );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();

    PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( &startTrack );
    BOOST_REQUIRE( startItem );

    PNS::DIFF_PAIR pair;
    PNS::TOPOLOGY  topology( router.GetWorld() );

    BOOST_REQUIRE( topology.AssembleDiffPair( startItem, pair ) );

    BOOST_CHECK_EQUAL( pair.PLine().Width(), pcbIUScale.mmToIU( 0.085 ) );
    BOOST_CHECK_EQUAL( pair.NLine().Width(), pcbIUScale.mmToIU( 0.085 ) );

    checkLineUsesOnlyTrackWidth( pair.PLine() );
    checkLineUsesOnlyTrackWidth( pair.NLine() );
}


// Picking an inner target layer for a via sets a partial layer pair. A through via still has
// to span the whole board, or its annular ring stops being drawn below the target layer.
BOOST_FIXTURE_TEST_CASE( DiffPairThroughViaSpansFullStack, DIFF_PAIR_TUNING_WIDTH_FIXTURE )
{
    KI_TEST::LoadBoard( m_settingsManager, "issue23550/issue23550", m_board );
    BOOST_REQUIRE( m_board );

    PAD& startPad = static_cast<PAD&>( KI_TEST::RequireBoardItemWithTypeAndId(
            *m_board, PCB_PAD_T, KIID( "ac8b01c9-e917-4508-be81-bb61731d5b93" ) ) );

    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS_KICAD_IFACE_BASE  iface;
    PNS::ROUTER           router;

    iface.SetBoard( m_board.get() );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();
    router.LoadSettings( &settings );
    router.SetMode( PNS::PNS_MODE_ROUTE_DIFF_PAIR );

    PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( &startPad );
    BOOST_REQUIRE( startItem );

    const int pnsFront = iface.GetPNSLayerFromBoardLayer( F_Cu );
    const int pnsBack = iface.GetPNSLayerFromBoardLayer( B_Cu );
    const int pnsTarget = iface.GetPNSLayerFromBoardLayer( In11_Cu );

    BOOST_REQUIRE_MESSAGE( router.StartRouting( startPad.GetPosition(), startItem, pnsFront ), router.FailureReason() );

    PNS::SIZES_SETTINGS sizes( router.Sizes() );
    sizes.SetViaType( VIATYPE::THROUGH );
    sizes.SetViaDiameter( pcbIUScale.mmToIU( 0.6 ) );
    sizes.SetViaDrill( pcbIUScale.mmToIU( 0.3 ) );
    sizes.ClearLayerPairs();
    sizes.AddLayerPair( pnsFront, pnsTarget );
    router.UpdateSizes( sizes );

    router.ToggleViaPlacement();
    BOOST_REQUIRE( router.IsPlacingVia() );

    router.Move( startPad.GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 2 ), pcbIUScale.mmToIU( 2 ) ), nullptr );

    const PNS::ITEM_SET traces = router.Placer()->Traces();

    int viasChecked = 0;

    for( const PNS::ITEM* item : traces.CItems() )
    {
        if( !item->OfKind( PNS::ITEM::LINE_T ) )
            continue;

        const PNS::LINE* line = static_cast<const PNS::LINE*>( item );

        if( !line->EndsWithVia() )
            continue;

        const PNS::VIA& via = line->Via();
        viasChecked++;

        BOOST_CHECK_EQUAL( via.Layers().Start(), pnsFront );
        BOOST_CHECK_EQUAL( via.Layers().End(), pnsBack );
        BOOST_CHECK_EQUAL( via.HoleLayers().Start(), pnsFront );
        BOOST_CHECK_EQUAL( via.HoleLayers().End(), pnsBack );
    }

    router.StopRouting();

    BOOST_REQUIRE_EQUAL( viasChecked, 2 );
}


// Two straight tracks of a differential pair in no net chain, on a board built here: 0.2 mm wide, 0.2 mm apart. The
// positive net is 20 mm long; the negative one is aNegativeLength, with a 3 mm stub off it if aStub says so.
struct STRAIGHT_PAIR
{
    STRAIGHT_PAIR( int aNegativeLength, bool aStub )
    {
        NETINFO_ITEM* positive = new NETINFO_ITEM( &m_board, wxT( "D_P" ), 1 );
        NETINFO_ITEM* negative = new NETINFO_ITEM( &m_board, wxT( "D_N" ), 2 );
        m_board.Add( positive );
        m_board.Add( negative );

        const int  mm = pcbIUScale.mmToIU( 1 );
        const int  y = pcbIUScale.mmToIU( 0.4 );
        const auto add = [&]( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
        {
            PCB_TRACK* track = new PCB_TRACK( &m_board );
            track->SetStart( aStart );
            track->SetEnd( aEnd );
            track->SetWidth( pcbIUScale.mmToIU( 0.2 ) );
            track->SetLayer( F_Cu );
            track->SetNet( aNet );
            m_board.Add( track );
            return track;
        };

        add( { 0, 0 }, { 20 * mm, 0 }, positive );

        if( aStub )
        {
            add( { 0, y }, { 2 * mm, y }, negative );
            add( { 2 * mm, y }, { 2 * mm, y + 3 * mm }, negative );
            m_negative = add( { 2 * mm, y }, { aNegativeLength, y }, negative );
        }
        else
        {
            m_negative = add( { 0, y }, { aNegativeLength, y }, negative );
        }

        m_board.BuildConnectivity();

        // The meander placer asks the board's rules for the clearance between its own turns
        BOARD_DESIGN_SETTINGS& bds = m_board.GetDesignSettings();

        bds.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &bds );
        bds.m_DRCEngine->InitEngine( wxFileName() );
    }

    BOARD      m_board;
    PCB_TRACK* m_negative = nullptr;
};


// Tunes aPair from x = 4 mm to x = 18 mm on its negative track and returns how much longer the tuned result is. A
// target length of zero leaves the settings' own targets, as skew tuning needs.
static long long tuneStraightPair( STRAIGHT_PAIR& aPair, PNS::ROUTER_MODE aMode, long long aTargetLength )
{
    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    PNS_KICAD_IFACE_BASE  iface;
    PNS::ROUTER           router;

    iface.SetBoard( &aPair.m_board );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();
    router.LoadSettings( &settings );
    router.SetMode( aMode );

    PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( aPair.m_negative );
    BOOST_REQUIRE( startItem );

    const int y = pcbIUScale.mmToIU( 0.4 );

    BOOST_REQUIRE_MESSAGE( router.StartRouting( VECTOR2I( pcbIUScale.mmToIU( 4 ), y ), startItem,
                                                iface.GetPNSLayerFromBoardLayer( F_Cu ) ),
                           router.FailureReason() );

    PNS::MEANDER_PLACER_BASE* placer = static_cast<PNS::MEANDER_PLACER_BASE*>( router.Placer() );
    PNS::MEANDER_SETTINGS     meanders = placer->MeanderSettings();

    // The tuning pattern hands the placer the track's net class in its settings
    meanders.m_netClass = aPair.m_negative->GetEffectiveNetClass();

    if( aTargetLength )
        meanders.SetTargetLength( aTargetLength );

    placer->UpdateSettings( meanders );
    router.Move( VECTOR2I( pcbIUScale.mmToIU( 18 ), y ), nullptr );

    const long long delta = placer->TuningLengthDelta();

    router.StopRouting();

    return delta;
}


// The router meanders a pair only where it sees the two tracks running side by side at the pair's gap
BOOST_AUTO_TEST_CASE( DiffPairLengthTuningAddsMeanders )
{
    STRAIGHT_PAIR pair( pcbIUScale.mmToIU( 20 ), false );

    BOOST_CHECK_GT( tuneStraightPair( pair, PNS::PNS_MODE_TUNE_DIFF_PAIR, pcbIUScale.mmToIU( 25 ) ),
                    pcbIUScale.mmToIU( 1 ) );
}


// A pair in no net chain has no other net's length, nor a stub's, to take off its skew target. The path tuning
// measures on the negative net stops where the stub leaves it, 17 mm against the positive net's 20 mm.
BOOST_AUTO_TEST_CASE( SkewTuningOfAPairInNoChainIgnoresAStub )
{
    STRAIGHT_PAIR pair( pcbIUScale.mmToIU( 19 ), true );

    const long long delta = tuneStraightPair( pair, PNS::PNS_MODE_TUNE_DIFF_PAIR_SKEW, 0 );

    BOOST_CHECK_GT( delta, pcbIUScale.mmToIU( 2.9 ) );
    BOOST_CHECK_LT( delta, pcbIUScale.mmToIU( 3.1 ) );
}

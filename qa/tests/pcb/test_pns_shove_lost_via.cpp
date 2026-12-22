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
 * @file test_pns_shove_lost_via.cpp
 *
 * A shove that pushes the same via twice still knows where it is (#676). A line that was shoved and put back on the
 * shove's stack kept its end via where the first push had left it, and the shove failed when it looked for it there.
 */

#include <boost/test/unit_test.hpp>

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <advanced_config.h>
#include <board.h>
#include <pcb_track.h>
#include <scoped_set_reset.h>
#include <settings/settings_manager.h>

#include <router/pns_kicad_iface.h>
#include <router/pns_node.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_sizes_settings.h>

#include <memory>


// One drag of the router benchmark (nudge-shove, nudge 3): a power track on the bottom of the Jetson AGX Thor baseboard
// goes 2 mm up in steps of 0.1 mm and starts back down. At 1.1 mm on the way down, the shove pushes a via that it had
// pushed before. The steps matter: a jump straight to that place does not go the same way.
BOOST_AUTO_TEST_CASE( PNSShoveFollowsAViaItPushedTwice )
{
    constexpr int STEP = 100000;
    constexpr int STEPS_UP = 20;
    constexpr int STEPS_DOWN = 9;

    const VECTOR2I start( 134550000, 70400000 );

    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "../../../demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard", board );

    PCB_TRACK* dragged = nullptr;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( track->Type() == PCB_TRACE_T && track->GetLayer() == B_Cu && track->GetNetname() == wxT( "+3V3_AON" )
            && track->GetCenter() == start )
        {
            dragged = track;
        }
    }

    BOOST_REQUIRE( dragged );

    // Without the wall-clock limits, so that a slow machine goes the same way as a fast one
    ADVANCED_CFG&         config = const_cast<ADVANCED_CFG&>( ADVANCED_CFG::GetCfg() );
    SCOPED_SET_RESET<int> clusterTimeout( config.m_PNSProcessClusterTimeout, 1000000 );
    SCOPED_SET_RESET<int> branchTimeout( config.m_FollowBranchTimeout, 1000000 );

    PNS::ROUTING_SETTINGS settings( nullptr, "" );
    settings.Store();
    settings.Set( "shove_time_limit", 1000000 );
    settings.Load();
    settings.SetMode( PNS::RM_Shove );

    PNS_KICAD_IFACE_BASE iface;
    PNS::ROUTER          router;

    iface.SetBoard( board.get() );
    router.SetInterface( &iface );
    router.ClearWorld();
    router.SyncWorld();
    router.LoadSettings( &settings );
    router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );

    PNS::ITEM* startItem = router.GetWorld()->FindItemByParent( dragged );
    BOOST_REQUIRE( startItem );

    PNS::SIZES_SETTINGS sizes;
    iface.SetStartLayerFromPNS( iface.GetPNSLayerFromBoardLayer( B_Cu ) );
    iface.ImportSizes( sizes, startItem, nullptr, start );
    router.UpdateSizes( sizes );

    BOOST_REQUIRE( router.StartDragging( start, startItem, PNS::DM_ANY ) );

    bool didMove = false;

    for( int step = 1; step <= STEPS_UP + STEPS_DOWN; ++step )
    {
        int distance = step <= STEPS_UP ? step : 2 * STEPS_UP - step;
        didMove = router.Move( start - VECTOR2I( 0, distance * STEP ), nullptr );
    }

    BOOST_CHECK( didMove );

    router.StopRouting();
}

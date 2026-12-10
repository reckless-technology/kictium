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

#include <boost/test/unit_test.hpp>

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>

#include <map>
#include <utility>

// Connectivity built when a board is loaded answers as a rebuild of the same board does (#561). Pads and vias that keep
// copper only where something connects read connectivity to decide where they flash, so every such answer is compared:
// on the Jetson AGX Thor baseboard demo, 466 of whose 3235 vias remove their unconnected rings.

namespace
{
using FLASH_KEY = std::pair<const BOARD_ITEM*, PCB_LAYER_ID>;


std::map<FLASH_KEY, bool> flashedLayers( const BOARD& aBoard )
{
    std::map<FLASH_KEY, bool> flashed;
    LSET                      copper = aBoard.GetEnabledLayers() & LSET::AllCuMask();

    for( PCB_TRACK* track : aBoard.Tracks() )
    {
        if( track->Type() != PCB_VIA_T )
            continue;

        for( PCB_LAYER_ID layer : copper )
            flashed[{ track, layer }] = static_cast<PCB_VIA*>( track )->FlashLayer( layer );
    }

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            for( PCB_LAYER_ID layer : copper )
                flashed[{ pad, layer }] = pad->FlashLayer( layer );
        }
    }

    return flashed;
}


int countDifferences( const std::map<FLASH_KEY, bool>& aFirst, const std::map<FLASH_KEY, bool>& aSecond )
{
    int differences = 0;

    for( const auto& [key, isFlashed] : aFirst )
    {
        auto found = aSecond.find( key );

        if( found == aSecond.end() || found->second != isFlashed )
            ++differences;
    }

    return differences;
}
} // namespace


BOOST_AUTO_TEST_SUITE( ConnectivityRebuildParity )


BOOST_AUTO_TEST_CASE( LoadedConnectivityEqualsARebuild )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "../../../demos/jetson-agx-thor-baseboard/jetson-agx-thor-baseboard", board );

    const std::map<FLASH_KEY, bool> loaded = flashedLayers( *board );

    int conditionallyFlashed = 0;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( track->Type() == PCB_VIA_T && static_cast<PCB_VIA*>( track )->GetRemoveUnconnected() )
            ++conditionallyFlashed;
    }

    // The board still holds what the comparison is about
    BOOST_REQUIRE_GT( conditionallyFlashed, 0 );

    board->BuildConnectivity();
    const std::map<FLASH_KEY, bool> rebuilt = flashedLayers( *board );

    board->BuildConnectivity();
    const std::map<FLASH_KEY, bool> rebuiltAgain = flashedLayers( *board );

    BOOST_CHECK_EQUAL( rebuilt.size(), loaded.size() );
    BOOST_CHECK_EQUAL( countDifferences( loaded, rebuilt ), 0 );
    BOOST_CHECK_EQUAL( countDifferences( rebuilt, rebuiltAgain ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()

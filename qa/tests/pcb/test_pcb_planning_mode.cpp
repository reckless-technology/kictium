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

#include <algorithm>
#include <cmath>

#include <lset.h>
#include <tools/pcb_measure_model.h>
#include <tools/pcb_planning_mode.h>
#include <widgets/pcb_layer_tab_bar_model.h>


BOOST_AUTO_TEST_SUITE( PcbPlanningMode )

BOOST_AUTO_TEST_CASE( KeepsOnlyTheMechanicalAndEdgeLayers )
{
    const LSET enabled = LSET::AllLayersMask();
    const LSET kept = PlanningModeLayers( enabled );

    BOOST_CHECK( kept.test( Edge_Cuts ) );
    BOOST_CHECK( kept.test( Margin ) );
    BOOST_CHECK( kept.test( Dwgs_User ) );
    BOOST_CHECK( kept.test( User_1 ) );
    BOOST_CHECK( kept.test( User_45 ) );

    BOOST_CHECK( !kept.test( F_Cu ) );
    BOOST_CHECK( !kept.test( B_Cu ) );
    BOOST_CHECK( !kept.test( In1_Cu ) );
    BOOST_CHECK( !kept.test( F_SilkS ) );
    BOOST_CHECK( !kept.test( F_Mask ) );
    BOOST_CHECK( !kept.test( F_CrtYd ) );
    BOOST_CHECK( !kept.test( B_Fab ) );
}


BOOST_AUTO_TEST_CASE( NeverShowsALayerTheBoardDoesNotHave )
{
    const LSET enabled = LSET( { F_Cu, B_Cu, Edge_Cuts, User_1 } );
    const LSET kept = PlanningModeLayers( enabled );

    BOOST_CHECK( kept.test( Edge_Cuts ) );
    BOOST_CHECK( kept.test( User_1 ) );
    BOOST_CHECK( !kept.test( User_2 ) );
    BOOST_CHECK( !kept.test( Dwgs_User ) );
}


BOOST_AUTO_TEST_CASE( TabBarShowsOnlyThoseLayers )
{
    const LSET                      enabled = LSET::AllLayersMask();
    const std::vector<PCB_LAYER_ID> tabs = LayerTabOrder( PlanningModeLayers( enabled ), enabled );

    BOOST_REQUIRE( !tabs.empty() );

    for( PCB_LAYER_ID layer : tabs )
        BOOST_CHECK_MESSAGE( !IsCopperLayer( layer ) && layer != F_SilkS && layer != B_SilkS,
                             "tab for layer " << layer );

    BOOST_CHECK( std::find( tabs.begin(), tabs.end(), Edge_Cuts ) != tabs.end() );
}


// The region and the ghosts are told apart by brightness alone, for a viewer who cannot tell hues apart. The canvas
// shows the layer at about half strength (the UI case measures the picture), so the colors are set far apart
BOOST_AUTO_TEST_CASE( ColorsReadByLuminance )
{
    const PLANNING_COLORS colors = PlanningModeColors();
    const KIGFX::COLOR4D  canvas( 0.0, 0.0, 0.0, 1.0 );

    BOOST_CHECK_GE( ContrastRatio( colors.m_region, canvas ), 10.0 );
    BOOST_CHECK_GE( ContrastRatio( colors.m_region, colors.m_ghost ), 10.0 );

    // Nothing rests on the hue: the region keeps its contrast when its three channels are replaced by its luminance
    const double         luminance = RelativeLuminance( colors.m_region );
    const double         gray = std::pow( luminance, 1.0 / 2.2 );
    const KIGFX::COLOR4D grayRegion( gray, gray, gray, 1.0 );

    BOOST_CHECK_GE( ContrastRatio( grayRegion, colors.m_ghost ), 9.0 );
}

BOOST_AUTO_TEST_SUITE_END()

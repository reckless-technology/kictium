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
 * One board asks for the same missing connections every time (#1251).  Items whose ends lie on one point, on layers
 * which do not meet, were chained in the order their groups lay in memory, so the rule check named other pairs of
 * them from run to run.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <connectivity/connectivity_algo.h>
#include <connectivity/connectivity_data.h>
#include <connectivity/connectivity_items.h>
#include <netinfo.h>
#include <pcb_track.h>

#include <set>


BOOST_AUTO_TEST_SUITE( RatsnestOrder )


/// Six tracks on six layers which end on one point, added in the order given, and what the board still misses
static std::set<std::pair<wxString, wxString>> missingConnections( const std::vector<int>& aOrder )
{
    const std::vector<PCB_LAYER_ID> layers = { F_Cu, In1_Cu, In2_Cu, In3_Cu, In4_Cu, B_Cu };

    BOARD board;
    board.SetCopperLayerCount( static_cast<int>( layers.size() ) );

    NETINFO_ITEM* net = new NETINFO_ITEM( &board, wxS( "A" ) );
    board.Add( net );

    for( int index : aOrder )
    {
        PCB_TRACK* track = new PCB_TRACK( &board );
        const_cast<KIID&>( track->m_Uuid ) =
                KIID( wxString::Format( wxS( "00000000-0000-0000-0000-00000000000%d" ), index + 1 ) );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 1.0 + index ), pcbIUScale.mmToIU( 1.0 ) ) );
        track->SetWidth( pcbIUScale.mmToIU( 0.2 ) );
        track->SetLayer( layers[index] );
        track->SetNet( net );
        board.Add( track );
    }

    board.BuildConnectivity();

    std::set<std::pair<wxString, wxString>> missing;

    board.GetConnectivity()->RunOnUnconnectedEdges(
            [&]( CN_EDGE& aEdge )
            {
                wxString first = aEdge.GetSourceNode()->Parent()->m_Uuid.AsString();
                wxString second = aEdge.GetTargetNode()->Parent()->m_Uuid.AsString();

                if( second < first )
                    std::swap( first, second );

                missing.emplace( first, second );
                return true;
            } );

    return missing;
}


BOOST_AUTO_TEST_CASE( TracksEndingOnOnePointAreJoinedAlike )
{
    const std::set<std::pair<wxString, wxString>> first = missingConnections( { 0, 1, 2, 3, 4, 5 } );

    BOOST_CHECK_EQUAL( first.size(), 5 );

    for( const std::vector<int>& order : { std::vector<int>{ 5, 4, 3, 2, 1, 0 }, std::vector<int>{ 2, 5, 0, 3, 1, 4 },
                                           std::vector<int>{ 1, 3, 5, 0, 2, 4 } } )
    {
        BOOST_CHECK( missingConnections( order ) == first );
    }
}


BOOST_AUTO_TEST_SUITE_END()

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


#include "pcb_connecting_copper.h"

#include <deque>
#include <map>
#include <memory>

#include <board.h>
#include <connectivity/connectivity_data.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>


std::vector<PCB_TRACK*> ConnectingCopper( BOARD& aBoard, const std::set<const FOOTPRINT*>& aMoving )
{
    std::shared_ptr<CONNECTIVITY_DATA> connectivity = aBoard.GetConnectivity();

    // What touches each piece of copper, looked up once
    std::map<PCB_TRACK*, std::vector<PCB_TRACK*>> neighbors;

    const auto neighborsOf = [&]( PCB_TRACK* aTrack ) -> const std::vector<PCB_TRACK*>&
    {
        auto found = neighbors.find( aTrack );

        if( found != neighbors.end() )
            return found->second;

        std::vector<PCB_TRACK*>& list = neighbors[aTrack];

        for( BOARD_CONNECTED_ITEM* item : connectivity->GetConnectedItems( aTrack, EXCLUDE_ZONES ) )
        {
            if( item != aTrack
                && ( item->Type() == PCB_TRACE_T || item->Type() == PCB_ARC_T || item->Type() == PCB_VIA_T ) )
            {
                list.push_back( static_cast<PCB_TRACK*>( item ) );
            }
        }

        return list;
    };

    std::vector<PAD*> pads;

    for( const FOOTPRINT* footprint : aMoving )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNetCode() > 0 )
                pads.push_back( pad );
        }
    }

    std::set<PCB_TRACK*>    joining;
    std::vector<PCB_TRACK*> ordered;

    // The copper on the shortest way from each moving pad to each pad of another moving part on its net. A branch off
    // the way to a part that stays is not on any such way, so it stays.
    for( size_t first = 0; first < pads.size(); ++first )
    {
        for( size_t second = first + 1; second < pads.size(); ++second )
        {
            PAD* from = pads[first];
            PAD* to = pads[second];

            if( from->GetParentFootprint() == to->GetParentFootprint() || from->GetNetCode() != to->GetNetCode() )
                continue;

            const std::vector<PCB_TRACK*> ends = connectivity->GetConnectedTracks( to );
            const std::set<PCB_TRACK*>    targets( ends.begin(), ends.end() );

            std::map<PCB_TRACK*, PCB_TRACK*> cameFrom;
            std::deque<PCB_TRACK*>           queue;

            for( PCB_TRACK* start : connectivity->GetConnectedTracks( from ) )
            {
                cameFrom[start] = nullptr;
                queue.push_back( start );
            }

            PCB_TRACK* reached = nullptr;

            while( !queue.empty() && !reached )
            {
                PCB_TRACK* track = queue.front();
                queue.pop_front();

                if( targets.count( track ) )
                {
                    reached = track;
                    break;
                }

                for( PCB_TRACK* next : neighborsOf( track ) )
                {
                    if( cameFrom.emplace( next, track ).second )
                        queue.push_back( next );
                }
            }

            for( PCB_TRACK* track = reached; track; track = cameFrom[track] )
            {
                if( joining.insert( track ).second )
                    ordered.push_back( track );
            }
        }
    }

    return ordered;
}

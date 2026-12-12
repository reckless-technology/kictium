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

#include "pcb_netlist_status.h"

#include <algorithm>

#include <wx/intl.h>

#include <board.h>
#include <connectivity/connectivity_data.h>
#include <footprint.h>
#include <length_delay_calculation/length_delay_calculation.h>
#include <pad.h>
#include <pcb_track.h>
#include <ratsnest/ratsnest_data.h>
#include <string_utils.h>

#include "pcb_measure_model.h"


std::vector<NET_STATUS> CollectNetStatus( const BOARD& aBoard, const std::set<int>* aOnlyNetCodes )
{
    LENGTH_DELAY_CALCULATION* calculation = aBoard.GetLengthCalculation();

    // One pass over the board, items grouped by net, as the Net Inspector does it
    std::map<int, std::vector<LENGTH_DELAY_CALCULATION_ITEM>> itemsByNet;

    auto isWanted = [&]( int aNetCode )
    {
        return aNetCode > 0 && ( !aOnlyNetCodes || aOnlyNetCodes->count( aNetCode ) );
    };

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( isWanted( track->GetNetCode() ) )
            itemsByNet[track->GetNetCode()].push_back( calculation->GetLengthCalculationItem( track ) );
    }

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( const PAD* pad : footprint->Pads() )
        {
            if( isWanted( pad->GetNetCode() ) )
                itemsByNet[pad->GetNetCode()].push_back( calculation->GetLengthCalculationItem( pad ) );
        }
    }

    constexpr PATH_OPTIMISATIONS optimisations = {
        .OptimiseVias = true, .MergeTracks = true, .OptimiseTracesInPads = true, .InferViaInPad = false
    };

    std::vector<NET_STATUS> statuses;

    for( auto& [netCode, items] : itemsByNet )
    {
        const NETINFO_ITEM* net = aBoard.FindNet( netCode );

        if( !net )
            continue;

        const LENGTH_DELAY_STATS stats = calculation->CalculateLengthDetails(
                items, optimisations, nullptr, nullptr, LENGTH_DELAY_LAYER_OPT::WITH_LAYER_DETAIL );

        NET_STATUS status;

        status.netCode = netCode;
        // The name as a person reads it: a net name keeps a slash in a label as {slash}, and the like (#472)
        status.name = UnescapeString( net->GetNetname() );
        status.padCount = stats.NumPads;
        status.viaCount = stats.NumVias;
        status.routedLength = stats.TotalLength();

        if( stats.LayerLengths )
            status.layerLengths = *stats.LayerLengths;

        if( RN_NET* ratsnest = aBoard.GetConnectivity()->GetRatsnestForNet( netCode ) )
        {
            status.unroutedConnections = static_cast<int>( ratsnest->GetUnsortedEdges().size() );
            status.unroutedLength = ratsnest->GetTotalAirlineLength();
        }

        statuses.push_back( std::move( status ) );
    }

    std::sort( statuses.begin(), statuses.end(),
               []( const NET_STATUS& aFirst, const NET_STATUS& aSecond )
               {
                   return StrNumCmp( aFirst.name, aSecond.name, CMP_T::IGNORE_CASE ) < 0;
               } );

    return statuses;
}


wxString BuildNetStatusLine( const BOARD& aBoard, const NET_STATUS& aStatus, EDA_UNITS aUnits )
{
    wxString line = wxString::Format( _( "%s: %d pads, %d vias, routed %s" ), aStatus.name, aStatus.padCount,
                                      aStatus.viaCount, FormatMeasureValue( aStatus.routedLength, aUnits ) );

    wxString layers;

    for( const auto& [layer, length] : aStatus.layerLengths )
    {
        if( length <= 0 )
            continue;

        if( !layers.IsEmpty() )
            layers += wxS( ", " );

        layers += aBoard.GetLayerName( layer ) + wxS( " " ) + FormatMeasureValueInUnit( length, aUnits );
    }

    if( !layers.IsEmpty() )
        line += wxString::Format( _( " (%s)" ), layers );

    if( aStatus.IsComplete() )
    {
        line += _( ", complete" );
    }
    else
    {
        line += wxString::Format( _( ", incomplete: %d connections left, %s of airline" ), aStatus.unroutedConnections,
                                  FormatMeasureValue( aStatus.unroutedLength, aUnits ) );
    }

    return line;
}


wxString BuildNetlistStatusReport( const BOARD& aBoard, EDA_UNITS aUnits )
{
    const std::vector<NET_STATUS> statuses = CollectNetStatus( aBoard );

    int     completeNets = 0;
    int     connectionsLeft = 0;
    int64_t totalRouted = 0;

    for( const NET_STATUS& status : statuses )
    {
        completeNets += status.IsComplete() ? 1 : 0;
        connectionsLeft += status.unroutedConnections;
        totalRouted += status.routedLength;
    }

    wxString report = _( "Netlist Status\n" );

    report += wxString( wxS( '-' ), _( "Netlist Status" ).length() ) + wxS( "\n" );
    report += wxString::Format( _( "Nets with something on them: %d\n" ), static_cast<int>( statuses.size() ) );
    report += wxString::Format( _( "Complete nets: %d\n" ), completeNets );
    report += wxString::Format( _( "Incomplete nets: %d\n" ), static_cast<int>( statuses.size() ) - completeNets );
    report += wxString::Format( _( "Connections left to route: %d\n" ), connectionsLeft );
    report += wxString::Format( _( "Total routed length: %s\n" ), FormatMeasureValue( totalRouted, aUnits ) );

    if( statuses.empty() )
    {
        report += _( "\nThere are no nets with anything on them.\n" );
        return report;
    }

    report += wxS( "\n" );

    for( const NET_STATUS& status : statuses )
        report += BuildNetStatusLine( aBoard, status, aUnits ) + wxS( "\n" );

    return report;
}

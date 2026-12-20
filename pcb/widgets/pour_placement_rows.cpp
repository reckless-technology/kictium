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

#include "pour_placement_rows.h"

#include <algorithm>
#include <memory>
#include <utility>

#include <wx/intl.h>

#include <board.h>
#include <lset.h>
#include <netinfo.h>
#include <zone.h>


wxString PourDefaultName()
{
    return _( "Polygon Pour" );
}


POUR_PLACEMENT_CHOICES PourPlacementChoices( const BOARD& aBoard )
{
    POUR_PLACEMENT_CHOICES choices;

    choices.netCodes.push_back( NETINFO_LIST::UNCONNECTED );
    choices.netNames.Add( _( "No Net" ) );

    for( NETINFO_ITEM* net : aBoard.GetNetInfo() )
    {
        if( net->GetNetCode() == NETINFO_LIST::UNCONNECTED )
            continue;

        choices.netCodes.push_back( net->GetNetCode() );
        choices.netNames.Add( net->GetNetname() );
    }

    for( PCB_LAYER_ID layer : aBoard.GetEnabledLayers().CuStack() )
    {
        choices.layers.push_back( layer );
        choices.layerNames.Add( aBoard.GetLayerName( layer ) );
    }

    return choices;
}


int PourPlacementNet( const ZONE* aPourBeingPlaced, const std::optional<int>& aChosenNet,
                      const std::set<int>& aHighlightedNets )
{
    if( aPourBeingPlaced )
        return aPourBeingPlaced->GetNetCode();

    if( aChosenNet )
        return *aChosenNet;

    return aHighlightedNets.empty() ? NETINFO_LIST::UNCONNECTED : *aHighlightedNets.begin();
}


bool KeepPourPlacementOnBoard( const POUR_PLACEMENT_CHOICES& aChoices, const POUR_PLACEMENT_STORES& aStores )
{
    auto hasNet = [&]( int aNet )
    {
        return std::find( aChoices.netCodes.begin(), aChoices.netCodes.end(), aNet ) != aChoices.netCodes.end();
    };

    auto hasLayer = [&]( PCB_LAYER_ID aLayer )
    {
        return std::find( aChoices.layers.begin(), aChoices.layers.end(), aLayer ) != aChoices.layers.end();
    };

    bool isChanged = false;

    if( aStores.chosenNet && aStores.chosenNet->has_value() && !hasNet( **aStores.chosenNet ) )
    {
        *aStores.chosenNet = NETINFO_LIST::UNCONNECTED;
        isChanged = true;
    }

    // A board always has copper layers; with none listed there is nothing to fall back to
    if( aStores.layer && !aChoices.layers.empty() && !hasLayer( *aStores.layer ) )
    {
        *aStores.layer = aChoices.layers.front();
        isChanged = true;
    }

    if( ZONE* zone = aStores.pourBeingPlaced ? aStores.pourBeingPlaced() : nullptr )
    {
        if( !hasNet( zone->GetNetCode() ) )
        {
            zone->SetNetCode( NETINFO_LIST::UNCONNECTED );
            isChanged = true;
        }

        if( !aChoices.layers.empty() && !hasLayer( zone->GetLayer() ) )
        {
            zone->SetLayer( aChoices.layers.front() );
            isChanged = true;
        }
    }

    return isChanged;
}


DOCUMENT_PROPERTIES BuildPourPlacementRows( const POUR_PLACEMENT_CHOICES& aChoices,
                                            const POUR_PLACEMENT_STORES&  aStores )
{
    // The rows keep their own copies of the codes and the layers, in the order of their choices
    auto netCodes = std::make_shared<std::vector<int>>( aChoices.netCodes );
    auto layers = std::make_shared<std::vector<PCB_LAYER_ID>>( aChoices.layers );

    DOCUMENT_PROPERTIES rows;
    const wxString&     group = POUR_PLACEMENT_KEYS::GROUP;

    rows.push_back( DOCUMENT_PROPERTY::Choice(
            group, POUR_PLACEMENT_KEYS::NET, _( "Net" ), aChoices.netNames,
            [aStores, netCodes]()
            {
                const int net =
                        PourPlacementNet( aStores.pourBeingPlaced(), *aStores.chosenNet, aStores.highlightedNets() );
                auto found = std::find( netCodes->begin(), netCodes->end(), net );
                return found == netCodes->end() ? 0 : static_cast<int>( found - netCodes->begin() );
            },
            [aStores, netCodes]( int aIndex )
            {
                if( aIndex < 0 || aIndex >= static_cast<int>( netCodes->size() ) )
                    return;

                *aStores.chosenNet = ( *netCodes )[aIndex];

                if( ZONE* zone = aStores.pourBeingPlaced() )
                    zone->SetNetCode( **aStores.chosenNet );
            } ) );

    // Changing the layer switches the editor's current layer, as it does in Altium
    rows.push_back( DOCUMENT_PROPERTY::Choice(
            group, POUR_PLACEMENT_KEYS::LAYER, _( "Layer" ), aChoices.layerNames,
            [aStores, layers]()
            {
                auto found = std::find( layers->begin(), layers->end(), aStores.activeLayer() );
                return found == layers->end() ? 0 : static_cast<int>( found - layers->begin() );
            },
            [aStores, layers]( int aIndex )
            {
                if( aIndex < 0 || aIndex >= static_cast<int>( layers->size() ) )
                    return;

                aStores.setActiveLayer( ( *layers )[aIndex] );
                *aStores.layer = ( *layers )[aIndex];

                if( ZONE* zone = aStores.pourBeingPlaced() )
                    zone->SetLayer( ( *layers )[aIndex] );
            } ) );

    rows.push_back( DOCUMENT_PROPERTY::Text(
            group, POUR_PLACEMENT_KEYS::NAME, _( "Name" ),
            [aStores]() -> wxString
            {
                if( ZONE* zone = aStores.pourBeingPlaced() )
                    return zone->GetZoneName();

                return *aStores.name;
            },
            [aStores]( const wxString& aName )
            {
                *aStores.name = aName;

                if( ZONE* zone = aStores.pourBeingPlaced() )
                    zone->SetZoneName( aName );
            } ) );

    // The Fill Style and its fields edit the fill chosen, which the pour under way takes at once, the next pour when
    // it is placed, and the next placement when it pauses
    for( DOCUMENT_PROPERTY& row : BuildPourFillProperties( group, aStores.fill ) )
        rows.push_back( std::move( row ) );

    return rows;
}

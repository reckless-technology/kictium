/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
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

#include "altium_pcb_layer_plan.h"

#include "altium_pcb_writing.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <fmt/format.h>
#include <layer_ids.h>

namespace ALTIUM_PCB_WRITING
{

const char* mechanicalKind( PCB_LAYER_ID aLayer )
{
    switch( aLayer )
    {
    case F_Fab: return "AssemblyTop";
    case B_Fab: return "AssemblyBottom";
    case F_CrtYd: return "CourtyardTop";
    case B_CrtYd: return "CourtyardBottom";
    case F_Adhes: return "GluePointsTop";
    case B_Adhes: return "GluePointsBottom";
    case Cmts_User: return "AssemblyNotes";
    case Dwgs_User: return "Dimensions";
    case Edge_Cuts: return "Board";
    default: return nullptr;
    }
}


const char* kindLayerName( const char* aKind )
{
    // The names Altium Designer 21 gives a layer of each type (#969): Top and Bottom and the type for a pair of
    // layers, the type's own name for a single one
    static const std::map<std::string, const char*> names = {
        { "AssemblyTop", "Top Assembly" },
        { "AssemblyBottom", "Bottom Assembly" },
        { "CourtyardTop", "Top Courtyard" },
        { "CourtyardBottom", "Bottom Courtyard" },
        { "GluePointsTop", "Top Glue Points" },
        { "GluePointsBottom", "Bottom Glue Points" },
        { "AssemblyNotes", "Assembly Notes" },
        { "Dimensions", "Dimensions" },
        { "Board", "Board" },
    };

    if( !aKind )
        return nullptr;

    auto found = names.find( aKind );
    return found == names.end() ? nullptr : found->second;
}


namespace
{
    /// The layer's name if the board's user gave it one, else empty: an Altium name is then written (#969)
    std::string userLayerName( BOARD& aBoard, PCB_LAYER_ID aLayer )
    {
        const wxString name = aBoard.GetLayerName( aLayer );

        return name == BOARD::GetStandardLayerName( aLayer ) ? std::string() : std::string( name.utf8_str() );
    }
} // namespace


std::vector<LAYER_PAIR> userLayerPairs( const BOARD& aBoard )
{
    std::vector<LAYER_PAIR> pairs;

    for( PCB_LAYER_ID layer : USER_LAYERS )
    {
        const PCB_LAYER_ID back = aBoard.FlipLayer( layer );

        if( back != layer && aBoard.GetLayerType( layer ) == LT_FRONT )
            pairs.emplace_back( layer, back );
    }

    return pairs;
}


std::map<int, STACK_LAYER> stackLayers( BOARD& aBoard, const LAYER_PLAN& aPlan, int aCopperCount,
                                        const std::vector<int>& aCopperNumbers )
{
    std::map<int, STACK_LAYER> layers;

    // Names: copper by its place in the stack, the others by their own layers; only the names a user gave, so that a
    // layer the user left alone has Altium's name, as in a board Altium makes (#969)
    std::vector<PCB_LAYER_ID> copper;

    for( int i = 0; i < aCopperCount; i++ )
    {
        if( i == 0 )
            copper.push_back( F_Cu );
        else if( i == aCopperCount - 1 )
            copper.push_back( B_Cu );
        else
            copper.push_back( static_cast<PCB_LAYER_ID>( B_Cu + 2 * i ) );
    }

    for( size_t i = 0; i < copper.size() && i < aCopperNumbers.size(); i++ )
        layers[aCopperNumbers[i]].name = userLayerName( aBoard, copper[i] );

    for( PCB_LAYER_ID layer : { F_SilkS, B_SilkS, F_Paste, B_Paste, F_Mask, B_Mask } )
        layers[aPlan.Altium( layer )].name = userLayerName( aBoard, layer );

    for( const auto& [layer, slot] : aPlan.Mechanical() )
        layers[ALTIUM_FIRST_MECHANICAL + slot - 1].name = userLayerName( aBoard, layer );

    // The copper and the dielectric under it, down the stack
    const BOARD_STACKUP& stackup = aBoard.GetDesignSettings().GetStackupDescriptor();
    size_t               copperIndex = 0;
    STACK_LAYER*         current = nullptr;
    bool                 hasDielectric = false;
    int64_t              dielectricThickness = 0;

    auto finishDielectric = [&]()
    {
        if( current && hasDielectric )
            current->dielectricHeight = milText( static_cast<int>( dielectricThickness ) );

        hasDielectric = false;
        dielectricThickness = 0;
    };

    for( const BOARD_STACKUP_ITEM* item : stackup.GetList() )
    {
        if( item->GetType() == BS_ITEM_TYPE_COPPER )
        {
            finishDielectric();

            if( copperIndex >= aCopperNumbers.size() )
                break;

            current = &layers[aCopperNumbers[copperIndex++]];
            current->copperThickness = milText( item->GetThickness() );
        }
        else if( item->GetType() == BS_ITEM_TYPE_DIELECTRIC && current )
        {
            for( int sub = 0; sub < std::max( item->GetSublayersCount(), 1 ); sub++ )
            {
                if( !hasDielectric )
                {
                    current->dielectricMaterial = std::string( item->GetMaterial( sub ).utf8_str() );
                    current->dielectricConstant = fmt::format( "{:.3f}", item->GetEpsilonR( sub ) );
                }

                hasDielectric = true;
                dielectricThickness += item->GetThickness( sub );
            }
        }
    }

    finishDielectric();
    return layers;
}

} // namespace ALTIUM_PCB_WRITING

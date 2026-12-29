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
 * The via types a route can change layer through (R10, #528).
 */

#include "via_type_choice.h"

#include <algorithm>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <board_stackup_manager/stackup_predefined_prms.h>
#include <drc/drc_engine.h>
#include <netinfo.h>
#include <pcb_track.h>

namespace
{

/// Whether @a aLayer is one of the board's two outside copper layers
bool isOutside( PCB_LAYER_ID aLayer )
{
    return aLayer == F_Cu || aLayer == B_Cu;
}


/**
 * Whether a micro via can join @a aFrom and @a aTo: the stackup puts exactly one dielectric between them, and it is not
 * core.  Sublayers are one lamination and count once, as DRC counts them.
 */
bool isOneHop( const BOARD_STACKUP& aStackup, PCB_LAYER_ID aFrom, PCB_LAYER_ID aTo )
{
    const std::vector<BOARD_STACKUP_ITEM*>& stack = aStackup.GetList();

    int first = -1;
    int last = -1;

    for( int index = 0; index < static_cast<int>( stack.size() ); ++index )
    {
        if( stack[index]->GetType() != BS_ITEM_TYPE_COPPER )
            continue;

        if( stack[index]->GetBrdLayerId() == aFrom || stack[index]->GetBrdLayerId() == aTo )
        {
            if( first < 0 )
                first = index;
            else
                last = index;
        }
    }

    if( first < 0 || last < 0 )
        return false;

    int dielectrics = 0;

    for( int index = first + 1; index < last; ++index )
    {
        if( !stack[index]->IsEnabled() || stack[index]->GetType() != BS_ITEM_TYPE_DIELECTRIC )
            continue;

        if( stack[index]->GetTypeName() == KEY_CORE )
            return false;

        dielectrics++;
    }

    return dielectrics == 1;
}

} // namespace


std::vector<VIATYPE> PossibleViaTypes( const BOARD_STACKUP& aStackup, PCB_LAYER_ID aFrom, PCB_LAYER_ID aTo )
{
    std::vector<VIATYPE> types = { VIATYPE::THROUGH };

    if( aFrom == aTo || ( isOutside( aFrom ) && isOutside( aTo ) ) )
        return types;

    types.push_back( isOutside( aFrom ) || isOutside( aTo ) ? VIATYPE::BLIND : VIATYPE::BURIED );

    if( isOneHop( aStackup, aFrom, aTo ) )
        types.push_back( VIATYPE::MICROVIA );

    return types;
}


std::vector<VIATYPE> ViaTypeChoices( const BOARD_STACKUP& aStackup, const VIA_LAYER_CHANGE& aChange,
                                     bool aStaysOnLayer )
{
    if( aStaysOnLayer || ( aChange.routeLayer != aChange.from && aChange.routeLayer != aChange.to ) )
        return { VIATYPE::THROUGH };

    return PossibleViaTypes( aStackup, aChange.from, aChange.to );
}


VIATYPE ViaTypeForLayerChange( const BOARD_STACKUP& aStackup, const VIA_LAYER_CHANGE& aChange,
                               std::optional<VIATYPE> aCommandType, std::optional<VIATYPE> aChosen )
{
    if( aCommandType )
        return *aCommandType;

    if( !aChosen )
        return VIATYPE::THROUGH;

    auto isBlindOrBuried = []( VIATYPE aType )
    {
        return aType == VIATYPE::BLIND || aType == VIATYPE::BURIED;
    };

    for( VIATYPE type : ViaTypeChoices( aStackup, aChange, false ) )
    {
        if( type == *aChosen || ( isBlindOrBuried( type ) && isBlindOrBuried( *aChosen ) ) )
            return type;
    }

    return VIATYPE::THROUGH;
}


void VIA_TYPE_MEMORY::Choose( const BOARD& aBoard, VIATYPE aType )
{
    m_board = aBoard.m_Uuid;
    m_type = aType;
}


std::optional<VIATYPE> VIA_TYPE_MEMORY::Chosen( const BOARD& aBoard ) const
{
    if( aBoard.m_Uuid != m_board )
        return std::nullopt;

    return m_type;
}


VIA_SIZES ViaSizesForType( BOARD& aBoard, VIATYPE aType, const VIA_LAYER_CHANGE& aChange, NETINFO_ITEM* aNet )
{
    BOARD_DESIGN_SETTINGS& bds = aBoard.GetDesignSettings();
    VIA_SIZES              sizes{ bds.m_ViasMinSize, bds.m_MinThroughDrill };

    if( !bds.UseNetClassVia() && aType != VIATYPE::MICROVIA )
        return { bds.GetCurrentViaSize(), bds.GetCurrentViaDrill() };

    PCB_VIA dummyVia( &aBoard );
    dummyVia.SetViaType( aType );
    dummyVia.SetLayerPair( aChange.from, aChange.to );

    if( aNet )
        dummyVia.SetNet( aNet );

    DRC_CONSTRAINT constraint = bds.m_DRCEngine->EvalRules( VIA_DIAMETER_CONSTRAINT, &dummyVia, nullptr, aChange.from );

    if( !constraint.IsNull() )
        sizes.diameter = constraint.m_Value.PinnedOpt();

    constraint = bds.m_DRCEngine->EvalRules( HOLE_SIZE_CONSTRAINT, &dummyVia, nullptr, aChange.from );

    if( !constraint.IsNull() )
        sizes.drill = constraint.m_Value.PinnedOpt();

    return sizes;
}


VIATYPE NextViaType( const std::vector<VIATYPE>& aTypes, VIATYPE aCurrent )
{
    if( aTypes.empty() )
        return aCurrent;

    auto found = std::find( aTypes.begin(), aTypes.end(), aCurrent );

    if( found == aTypes.end() || std::next( found ) == aTypes.end() )
        return aTypes.front();

    return *std::next( found );
}


VIA_SIZES VIA_SIZES_CACHE::Get( BOARD& aBoard, VIATYPE aType, const VIA_LAYER_CHANGE& aChange, NETINFO_ITEM* aNet )
{
    BOARD_DESIGN_SETTINGS& bds = aBoard.GetDesignSettings();
    const KEY              key{ &aBoard,
                                aType,
                                aChange.from,
                                aChange.to,
                                aNet,
                                bds.UseNetClassVia(),
                                bds.GetCurrentViaSize(),
                                bds.GetCurrentViaDrill() };

    if( m_key != key )
    {
        m_sizes = ViaSizesForType( aBoard, aType, aChange, aNet );
        m_key = key;
        m_evaluations++;
    }

    return m_sizes;
}

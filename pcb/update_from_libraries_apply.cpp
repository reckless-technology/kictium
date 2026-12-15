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
#include "update_from_libraries_apply.h"

#include <map>
#include <optional>
#include <vector>

#include <board.h>
#include <board_commit.h>
#include <footprint.h>
#include <pad.h>
#include <padstack.h>
#include <pcb_shape.h>
#include <zones.h>


UPDATE_LAYER_CLASS ClassifyUpdateLayer( PCB_LAYER_ID aLayer )
{
    if( aLayer == F_SilkS || aLayer == B_SilkS )
        return UPDATE_LAYER_CLASS::SILKSCREEN;

    if( aLayer == F_Fab || aLayer == B_Fab || aLayer == F_CrtYd || aLayer == B_CrtYd || aLayer == Dwgs_User
        || aLayer == Cmts_User || aLayer == Eco1_User || aLayer == Eco2_User || aLayer == Margin
        || IsUserLayer( aLayer ) )
    {
        return UPDATE_LAYER_CLASS::MECHANICAL;
    }

    return UPDATE_LAYER_CLASS::OTHER;
}


namespace
{

bool isClassUpdated( UPDATE_LAYER_CLASS aClass, const FOOTPRINT_UPDATE_OPTIONS& aOptions )
{
    switch( aClass )
    {
    case UPDATE_LAYER_CLASS::SILKSCREEN: return aOptions.m_isSilkscreenUpdated;
    case UPDATE_LAYER_CLASS::MECHANICAL: return aOptions.m_isMechanicalUpdated;
    case UPDATE_LAYER_CLASS::OTHER: return aOptions.m_isOtherLayersUpdated;
    }

    return true;
}


/// The graphics of a class the options keep: the library's go, the board's come back, in the same place.
void keepBoardGraphics( FOOTPRINT& aExisting, FOOTPRINT& aFresh, const FOOTPRINT_UPDATE_OPTIONS& aOptions )
{
    auto isKept = [&]( const BOARD_ITEM* aItem )
    {
        return aItem->Type() == PCB_SHAPE_T && !isClassUpdated( ClassifyUpdateLayer( aItem->GetLayer() ), aOptions );
    };

    std::vector<BOARD_ITEM*> libraryGraphics;

    for( BOARD_ITEM* item : aFresh.GraphicalItems() )
    {
        if( isKept( item ) )
            libraryGraphics.push_back( item );
    }

    for( BOARD_ITEM* item : libraryGraphics )
    {
        aFresh.Remove( item );
        delete item;
    }

    // The footprint is placed where the old one was, so the board's graphics keep their own coordinates
    for( BOARD_ITEM* item : aExisting.GraphicalItems() )
    {
        if( !isKept( item ) )
            continue;

        BOARD_ITEM* copy = static_cast<BOARD_ITEM*>( item->Clone() );
        copy->ResetUuidDirect();
        copy->SetParent( &aFresh );
        aFresh.Add( copy );
    }
}


/// A pad's attributes the update options name, as one copy has them.
struct PAD_ATTRIBUTES
{
    std::optional<int>    m_solderMaskMargin;
    std::optional<int>    m_pasteMargin;
    std::optional<double> m_pasteMarginRatio;
    std::optional<int>    m_thermalSpokeWidth;
    std::optional<int>    m_thermalGap;
    ZONE_CONNECTION       m_zoneConnection;
};


PAD_ATTRIBUTES attributesOf( const PAD& aPad )
{
    PCB_LAYER_ID layer = PADSTACK::ALL_LAYERS;

    return { aPad.GetLocalSolderMaskMargin(),          aPad.GetLocalSolderPasteMargin(),
             aPad.GetLocalSolderPasteMarginRatio(),    aPad.GetLocalThermalSpokeWidthOverride( layer ),
             aPad.GetLocalThermalGapOverride( layer ), aPad.GetLocalZoneConnection( layer ) };
}


std::map<wxString, PAD_ATTRIBUTES> attributesByNumber( const FOOTPRINT& aFootprint )
{
    std::map<wxString, PAD_ATTRIBUTES> attributes;

    for( const PAD* pad : aFootprint.Pads() )
        attributes.emplace( pad->GetNumber(), attributesOf( *pad ) );

    return attributes;
}


/// Each attribute from the library's pad when its box is ticked, from the board's pad of the same number when not
void setPadAttributes( FOOTPRINT& aFresh, const std::map<wxString, PAD_ATTRIBUTES>& aLibrary,
                       const std::map<wxString, PAD_ATTRIBUTES>& aBoard, const FOOTPRINT_UPDATE_OPTIONS& aOptions )
{
    PCB_LAYER_ID layer = PADSTACK::ALL_LAYERS;

    for( PAD* pad : aFresh.Pads() )
    {
        auto library = aLibrary.find( pad->GetNumber() );
        auto board = aBoard.find( pad->GetNumber() );

        if( library == aLibrary.end() )
            continue;

        // A pad the board's copy did not have takes the library's attributes whatever the boxes say
        const PAD_ATTRIBUTES& kept = board != aBoard.end() ? board->second : library->second;

        const PAD_ATTRIBUTES& mask = aOptions.m_isSolderMaskExpansionUpdated ? library->second : kept;
        pad->SetLocalSolderMaskMargin( mask.m_solderMaskMargin );

        const PAD_ATTRIBUTES& paste = aOptions.m_isPasteMaskExpansionUpdated ? library->second : kept;
        pad->SetLocalSolderPasteMargin( paste.m_pasteMargin );
        pad->SetLocalSolderPasteMarginRatio( paste.m_pasteMarginRatio );

        const PAD_ATTRIBUTES& thermal = aOptions.m_isThermalReliefUpdated ? library->second : kept;
        pad->SetLocalThermalSpokeWidthOverride( layer, thermal.m_thermalSpokeWidth );
        pad->SetLocalThermalGapOverride( layer, thermal.m_thermalGap );
        pad->SetLocalZoneConnection( layer, thermal.m_zoneConnection );
    }
}

} // namespace


void UpdateFootprintFromLibrary( BOARD& aBoard, FOOTPRINT* aExisting, FOOTPRINT* aFresh, BOARD_COMMIT& aCommit,
                                 FLIP_DIRECTION aFlipDirection, const FOOTPRINT_UPDATE_OPTIONS& aOptions )
{
    bool isText = aOptions.m_isTextUpdated;

    // The exchange carries some of the board pads' overrides over on its own, so both copies' are read first
    std::map<wxString, PAD_ATTRIBUTES> libraryPads = attributesByNumber( *aFresh );
    std::map<wxString, PAD_ATTRIBUTES> boardPads = attributesByNumber( *aExisting );

    aBoard.ExchangeFootprint(
            aExisting, aFresh, aCommit, aFlipDirection, false /* match pad positions */,
            isText /* delete extra texts */, isText /* reset text layers */, isText /* reset text effects */,
            false /* reset text positions */, isText /* reset text content */, false /* reset fabrication attributes */,
            false /* reset clearance overrides */, true /* reset 3D models */, false /* reset transform */ );

    // The old footprint is out of the board but alive until the commit is pushed
    keepBoardGraphics( *aExisting, *aFresh, aOptions );
    setPadAttributes( *aFresh, libraryPads, boardPads, aOptions );
}

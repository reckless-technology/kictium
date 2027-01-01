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

#include "pcb_layer_tab_bar_model.h"

#include <algorithm>

#include <wx/intl.h>


std::vector<PCB_LAYER_ID> LayerTabOrder( const LSET& aVisible, const LSET& aEnabled )
{
    const LSET shown = aVisible & aEnabled;

    std::vector<PCB_LAYER_ID> order;

    auto addIfShown = [&]( PCB_LAYER_ID aLayer )
    {
        if( shown.test( aLayer ) )
            order.push_back( aLayer );
    };

    for( PCB_LAYER_ID layer : shown.CuStack() )
        order.push_back( layer );

    static const PCB_LAYER_ID pairedTechnicalLayers[] = { F_SilkS, B_SilkS, F_Mask,  B_Mask,  F_Paste, B_Paste,
                                                          F_Adhes, B_Adhes, F_CrtYd, B_CrtYd, F_Fab,   B_Fab };

    for( PCB_LAYER_ID layer : pairedTechnicalLayers )
        addIfShown( layer );

    addIfShown( Edge_Cuts );
    addIfShown( Margin );

    // Everything else is a user layer; layer order keeps them in the order the Appearance panel lists them
    for( PCB_LAYER_ID layer : shown.Seq() )
    {
        // Rescue holds items of a rescued file and has no row in the Appearance panel either
        if( layer != Rescue && std::find( order.begin(), order.end(), layer ) == order.end() )
            order.push_back( layer );
    }

    return order;
}


bool IsLayerTabBarShown( int aSetting )
{
    return aSetting != LAYER_TAB_BAR_OFF;
}


int ToggledLayerTabBarSetting( int aSetting )
{
    return IsLayerTabBarShown( aSetting ) ? LAYER_TAB_BAR_OFF : LAYER_TAB_BAR_ON;
}


const std::vector<LAYER_TAB_SET>& AllLayerTabSets()
{
    static const std::vector<LAYER_TAB_SET> sets = { LAYER_TAB_SET::COPPER,     LAYER_TAB_SET::SILKSCREEN,
                                                     LAYER_TAB_SET::MASK,       LAYER_TAB_SET::PASTE,
                                                     LAYER_TAB_SET::MECHANICAL, LAYER_TAB_SET::KEEP_OUT,
                                                     LAYER_TAB_SET::USER };
    return sets;
}


wxString LayerTabSetLabel( LAYER_TAB_SET aSet )
{
    switch( aSet )
    {
    case LAYER_TAB_SET::COPPER: return _( "Copper Layers" );
    case LAYER_TAB_SET::SILKSCREEN: return _( "Silkscreen Layers" );
    case LAYER_TAB_SET::MASK: return _( "Solder Mask Layers" );
    case LAYER_TAB_SET::PASTE: return _( "Solder Paste Layers" );
    case LAYER_TAB_SET::MECHANICAL: return _( "Fabrication, Courtyard and Adhesive Layers" );
    case LAYER_TAB_SET::KEEP_OUT: return _( "Board Outline and Margin" );
    case LAYER_TAB_SET::USER: return _( "User Layers" );
    }

    return wxEmptyString;
}


LSET LayerTabSetLayers( LAYER_TAB_SET aSet, const LSET& aEnabled )
{
    LSET layers;

    switch( aSet )
    {
    case LAYER_TAB_SET::COPPER: layers = LSET::AllCuMask(); break;
    case LAYER_TAB_SET::SILKSCREEN: layers = LSET( { F_SilkS, B_SilkS } ); break;
    case LAYER_TAB_SET::MASK: layers = LSET( { F_Mask, B_Mask } ); break;
    case LAYER_TAB_SET::PASTE: layers = LSET( { F_Paste, B_Paste } ); break;
    case LAYER_TAB_SET::MECHANICAL: layers = LSET( { F_Fab, B_Fab, F_CrtYd, B_CrtYd, F_Adhes, B_Adhes } ); break;
    case LAYER_TAB_SET::KEEP_OUT: layers = LSET( { Edge_Cuts, Margin } ); break;
    case LAYER_TAB_SET::USER:
        layers = LSET::AllLayersMask();
        layers.reset( Rescue );

        for( LAYER_TAB_SET other : AllLayerTabSets() )
        {
            if( other != LAYER_TAB_SET::USER )
                layers &= ~LayerTabSetLayers( other, aEnabled );
        }

        break;
    }

    return layers & aEnabled;
}


LAYER_TAB_GROUP LayerTabGroup( PCB_LAYER_ID aLayer )
{
    const LSET all = LSET::AllLayersMask();

    if( LayerTabSetLayers( LAYER_TAB_SET::COPPER, all ).test( aLayer ) )
        return LAYER_TAB_GROUP::ELECTRICAL;

    const LSET mechanical =
            LayerTabSetLayers( LAYER_TAB_SET::MECHANICAL, all ) | LayerTabSetLayers( LAYER_TAB_SET::USER, all );

    return mechanical.test( aLayer ) ? LAYER_TAB_GROUP::MECHANICAL : LAYER_TAB_GROUP::OTHER;
}


LSET ApplyLayerTabCommand( LAYER_TAB_COMMAND aCommand, PCB_LAYER_ID aLayer, const LSET& aVisible, const LSET& aEnabled,
                           LAYER_TAB_SET aSet )
{
    switch( aCommand )
    {
    case LAYER_TAB_COMMAND::HIDE_THIS_LAYER:
    {
        LSET visible = aVisible;
        visible.reset( aLayer );
        return visible;
    }

    case LAYER_TAB_COMMAND::SHOW_ALL_LAYERS: return aVisible | aEnabled;

    case LAYER_TAB_COMMAND::SHOW_ONLY_COPPER_LAYERS: return aEnabled & LSET::AllCuMask();

    case LAYER_TAB_COMMAND::HIDE_SET: return aVisible & ~LayerTabSetLayers( aSet, aEnabled );

    case LAYER_TAB_COMMAND::SHOW_SET: return aVisible | LayerTabSetLayers( aSet, aEnabled );
    }

    return aVisible;
}


PCB_LAYER_ID LayerToActivateAfterHiding( PCB_LAYER_ID aHidden, const LSET& aVisible, const LSET& aEnabled )
{
    const std::vector<PCB_LAYER_ID> before = LayerTabOrder( aVisible, aEnabled );
    const std::vector<PCB_LAYER_ID> after = LayerTabOrder(
            ApplyLayerTabCommand( LAYER_TAB_COMMAND::HIDE_THIS_LAYER, aHidden, aVisible, aEnabled ), aEnabled );

    if( after.empty() )
        return UNDEFINED_LAYER;

    const auto position = std::find( before.begin(), before.end(), aHidden );

    // After hiding, the tab that followed the hidden one sits at the hidden one's index
    const size_t index = ( position == before.end() ) ? 0 : static_cast<size_t>( position - before.begin() );

    return after[std::min( index, after.size() - 1 )];
}


PCB_LAYER_ID SteppedVisibleLayer( PCB_LAYER_ID aActive, int aStep, const LSET& aVisible, const LSET& aEnabled )
{
    const std::vector<PCB_LAYER_ID> order = LayerTabOrder( aVisible, aEnabled );

    if( order.empty() )
        return UNDEFINED_LAYER;

    const auto position = std::find( order.begin(), order.end(), aActive );
    const int  count = static_cast<int>( order.size() );

    if( position == order.end() )
        return aStep >= 0 ? order.front() : order.back();

    const int index = static_cast<int>( position - order.begin() );

    // The sum is kept positive so that the remainder is too
    return order[( index + ( aStep >= 0 ? 1 : count - 1 ) ) % count];
}


LAYER_NAME_LENGTH LayerNameLengthFromSetting( int aSetting )
{
    switch( aSetting )
    {
    case 0: return LAYER_NAME_LENGTH::SHORT;
    case 1: return LAYER_NAME_LENGTH::MEDIUM;
    default: return LAYER_NAME_LENGTH::LONG;
    }
}


int LayerTabNumber( PCB_LAYER_ID aLayer, const LSET& aEnabled )
{
    const std::vector<PCB_LAYER_ID> order = LayerTabOrder( aEnabled, aEnabled );
    const auto                      position = std::find( order.begin(), order.end(), aLayer );

    return position == order.end() ? 0 : static_cast<int>( position - order.begin() ) + 1;
}


namespace
{
/// The short form of a layer's standard name
wxString shortLayerName( PCB_LAYER_ID aLayer )
{
    if( IsCopperLayer( aLayer ) )
    {
        if( aLayer == F_Cu )
            return wxS( "F.Cu" );

        if( aLayer == B_Cu )
            return wxS( "B.Cu" );

        return wxString::Format( wxS( "In%d" ), ( static_cast<int>( aLayer ) - In1_Cu ) / 2 + 1 );
    }

    switch( aLayer )
    {
    case F_SilkS: return wxS( "F.Silk" );
    case B_SilkS: return wxS( "B.Silk" );
    case F_Mask: return wxS( "F.Mask" );
    case B_Mask: return wxS( "B.Mask" );
    case F_Paste: return wxS( "F.Paste" );
    case B_Paste: return wxS( "B.Paste" );
    case F_Adhes: return wxS( "F.Adhes" );
    case B_Adhes: return wxS( "B.Adhes" );
    case F_CrtYd: return wxS( "F.Crt" );
    case B_CrtYd: return wxS( "B.Crt" );
    case F_Fab: return wxS( "F.Fab" );
    case B_Fab: return wxS( "B.Fab" );
    case Edge_Cuts: return wxS( "Edge" );
    case Margin: return wxS( "Margin" );
    case Dwgs_User: return wxS( "Dwgs" );
    case Cmts_User: return wxS( "Cmts" );
    case Eco1_User: return wxS( "Eco1" );
    case Eco2_User: return wxS( "Eco2" );
    default: break;
    }

    if( aLayer >= User_1 )
        return wxString::Format( wxS( "U%d" ), ( static_cast<int>( aLayer ) - User_1 ) / 2 + 1 );

    return wxEmptyString;
}
} // namespace


wxString LayerTabLabel( PCB_LAYER_ID aLayer, const wxString& aBoardName, LAYER_NAME_LENGTH aLength, int aNumber )
{
    wxString name = aBoardName;

    if( aLength == LAYER_NAME_LENGTH::MEDIUM )
        name = LSET::Name( aLayer );
    else if( aLength == LAYER_NAME_LENGTH::SHORT )
        name = shortLayerName( aLayer );

    if( name.IsEmpty() )
        name = aBoardName;

    if( aNumber > 0 )
        name = wxString::Format( wxS( "[%d] %s" ), aNumber, name );

    return name;
}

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

#include "pcb_stack_draw_order.h"

#include <algorithm>

#include <lseq.h>
#include <lset.h>
#include <wx/intl.h>


bool IsStackDrawOrderOn( int aSetting )
{
    return aSetting != STACK_DRAW_ORDER_OFF;
}


const std::vector<LAYER_DRAWING_CLASS>& DefaultLayerDrawingOrder()
{
    using C = LAYER_DRAWING_CLASS;

    // Altium's shipped Layer Drawing Order (Preferences > PCB Editor > Display, Altium 21.7.2, read 2026-12-03), nearest first
    static const std::vector<LAYER_DRAWING_CLASS> order = {
        C::MULTI_LAYER,           C::TOP_OVERLAY, C::BOTTOM_OVERLAY, C::CONNECT_LAYER,     C::CURRENT_LAYER,
        C::SIGNAL_LAYERS,         C::TOP_PASTE,   C::BOTTOM_PASTE,   C::TOP_SOLDER_MASK,   C::BOTTOM_SOLDER_MASK,
        C::INTERNAL_PLANE_LAYERS, C::DRILL_GUIDE, C::KEEP_OUT_LAYER, C::MECHANICAL_LAYERS, C::DRILL_DRAWING,
        C::VISIBLE_GRIDS
    };

    return order;
}


namespace
{
struct CLASS_NAME
{
    LAYER_DRAWING_CLASS drawingClass;
    const wxChar*       key;
};

const CLASS_NAME classNames[] = { { LAYER_DRAWING_CLASS::MULTI_LAYER, wxS( "multi_layer" ) },
                                  { LAYER_DRAWING_CLASS::TOP_OVERLAY, wxS( "top_overlay" ) },
                                  { LAYER_DRAWING_CLASS::BOTTOM_OVERLAY, wxS( "bottom_overlay" ) },
                                  { LAYER_DRAWING_CLASS::CONNECT_LAYER, wxS( "connect_layer" ) },
                                  { LAYER_DRAWING_CLASS::CURRENT_LAYER, wxS( "current_layer" ) },
                                  { LAYER_DRAWING_CLASS::SIGNAL_LAYERS, wxS( "signal_layers" ) },
                                  { LAYER_DRAWING_CLASS::TOP_PASTE, wxS( "top_paste" ) },
                                  { LAYER_DRAWING_CLASS::BOTTOM_PASTE, wxS( "bottom_paste" ) },
                                  { LAYER_DRAWING_CLASS::TOP_SOLDER_MASK, wxS( "top_solder_mask" ) },
                                  { LAYER_DRAWING_CLASS::BOTTOM_SOLDER_MASK, wxS( "bottom_solder_mask" ) },
                                  { LAYER_DRAWING_CLASS::INTERNAL_PLANE_LAYERS, wxS( "internal_plane_layers" ) },
                                  { LAYER_DRAWING_CLASS::DRILL_GUIDE, wxS( "drill_guide" ) },
                                  { LAYER_DRAWING_CLASS::KEEP_OUT_LAYER, wxS( "keep_out_layer" ) },
                                  { LAYER_DRAWING_CLASS::MECHANICAL_LAYERS, wxS( "mechanical_layers" ) },
                                  { LAYER_DRAWING_CLASS::DRILL_DRAWING, wxS( "drill_drawing" ) },
                                  { LAYER_DRAWING_CLASS::VISIBLE_GRIDS, wxS( "visible_grids" ) } };
} // namespace


wxString LayerDrawingClassKey( LAYER_DRAWING_CLASS aClass )
{
    for( const CLASS_NAME& name : classNames )
    {
        if( name.drawingClass == aClass )
            return wxString( name.key );
    }

    return wxString();
}


wxString LayerDrawingClassLabel( LAYER_DRAWING_CLASS aClass )
{
    switch( aClass )
    {
    case LAYER_DRAWING_CLASS::MULTI_LAYER: return _( "Multi Layer" );
    case LAYER_DRAWING_CLASS::TOP_OVERLAY: return _( "Top Overlay" );
    case LAYER_DRAWING_CLASS::BOTTOM_OVERLAY: return _( "Bottom Overlay" );
    case LAYER_DRAWING_CLASS::CONNECT_LAYER: return _( "Connect Layer" );
    case LAYER_DRAWING_CLASS::CURRENT_LAYER: return _( "Current Layer" );
    case LAYER_DRAWING_CLASS::SIGNAL_LAYERS: return _( "Signal Layers" );
    case LAYER_DRAWING_CLASS::TOP_PASTE: return _( "Top Paste" );
    case LAYER_DRAWING_CLASS::BOTTOM_PASTE: return _( "Bottom Paste" );
    case LAYER_DRAWING_CLASS::TOP_SOLDER_MASK: return _( "Top Solder Mask" );
    case LAYER_DRAWING_CLASS::BOTTOM_SOLDER_MASK: return _( "Bottom Solder Mask" );
    case LAYER_DRAWING_CLASS::INTERNAL_PLANE_LAYERS: return _( "Internal Plane Layers" );
    case LAYER_DRAWING_CLASS::DRILL_GUIDE: return _( "Drill Guide" );
    case LAYER_DRAWING_CLASS::KEEP_OUT_LAYER: return _( "Keep Out Layer" );
    case LAYER_DRAWING_CLASS::MECHANICAL_LAYERS: return _( "Mechanical Layers" );
    case LAYER_DRAWING_CLASS::DRILL_DRAWING: return _( "Drill Drawing" );
    case LAYER_DRAWING_CLASS::VISIBLE_GRIDS: return _( "Visible Grids" );
    }

    return wxEmptyString;
}


std::vector<LAYER_DRAWING_CLASS> LayerDrawingOrderFromKeys( const std::vector<wxString>& aKeys )
{
    const std::vector<LAYER_DRAWING_CLASS>& defaults = DefaultLayerDrawingOrder();
    std::vector<LAYER_DRAWING_CLASS>        order;

    for( const wxString& key : aKeys )
    {
        for( const CLASS_NAME& name : classNames )
        {
            if( key == name.key && std::find( order.begin(), order.end(), name.drawingClass ) == order.end() )
                order.push_back( name.drawingClass );
        }
    }

    if( order.empty() )
        return defaults;

    // A class the list lacks goes in before the first class after it in the default order that the list has, or last
    for( size_t i = 0; i < defaults.size(); ++i )
    {
        if( std::find( order.begin(), order.end(), defaults[i] ) != order.end() )
            continue;

        auto position = order.end();

        for( size_t j = i + 1; j < defaults.size() && position == order.end(); ++j )
            position = std::find( order.begin(), order.end(), defaults[j] );

        order.insert( position, defaults[i] );
    }

    return order;
}


std::vector<wxString> LayerDrawingOrderToKeys( const std::vector<LAYER_DRAWING_CLASS>& aOrder )
{
    std::vector<wxString> keys;

    for( LAYER_DRAWING_CLASS drawingClass : aOrder )
        keys.push_back( LayerDrawingClassKey( drawingClass ) );

    return keys;
}


size_t PromoteLayerDrawingClass( std::vector<LAYER_DRAWING_CLASS>& aOrder, size_t aIndex )
{
    if( aIndex == 0 || aIndex >= aOrder.size() )
        return aIndex;

    std::swap( aOrder[aIndex], aOrder[aIndex - 1] );
    return aIndex - 1;
}


size_t DemoteLayerDrawingClass( std::vector<LAYER_DRAWING_CLASS>& aOrder, size_t aIndex )
{
    if( aIndex + 1 >= aOrder.size() )
        return aIndex;

    std::swap( aOrder[aIndex], aOrder[aIndex + 1] );
    return aIndex + 1;
}


std::vector<PCB_LAYER_ID> StackLayersNearestFirst( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped,
                                                   const std::vector<LAYER_DRAWING_CLASS>& aClassOrder,
                                                   const LSET&                             aPlaneLayers )
{
    // KiCad's always-on-top layers cover Multi Layer and Connect Layer, and Drill Guide, Drill Drawing and Visible
    // Grids own no board layer, so those classes add nothing here
    const std::vector<LAYER_DRAWING_CLASS> classes =
            LayerDrawingOrderFromKeys( LayerDrawingOrderToKeys( aClassOrder ) );

    const PCB_LAYER_ID nearSilk = aIsFlipped ? B_SilkS : F_SilkS;
    const PCB_LAYER_ID farSilk = aIsFlipped ? F_SilkS : B_SilkS;

    std::vector<PCB_LAYER_ID> copper;

    for( PCB_LAYER_ID layer : LSET::AllCuMask( std::max( aCopperLayerCount, 2 ) ).CuStack() )
        copper.push_back( layer );

    if( aIsFlipped )
        std::reverse( copper.begin(), copper.end() );

    // Fabrication, courtyard and adhesive, the viewing side's first, then the user layers
    std::vector<PCB_LAYER_ID> mechanical = { aIsFlipped ? B_Fab : F_Fab,
                                             aIsFlipped ? B_CrtYd : F_CrtYd,
                                             aIsFlipped ? B_Adhes : F_Adhes,
                                             aIsFlipped ? F_Fab : B_Fab,
                                             aIsFlipped ? F_CrtYd : B_CrtYd,
                                             aIsFlipped ? F_Adhes : B_Adhes,
                                             Dwgs_User,
                                             Cmts_User,
                                             Eco1_User,
                                             Eco2_User };

    for( int i = 0; i < 45; ++i )
        mechanical.push_back( static_cast<PCB_LAYER_ID>( User_1 + 2 * i ) );

    // The current layer goes at its class's place, whatever it is, except that an overlay stays with the overlays
    const bool isActiveKnown =
            aActiveLayer != nearSilk && aActiveLayer != farSilk
            && ( std::find( copper.begin(), copper.end(), aActiveLayer ) != copper.end()
                 || std::find( mechanical.begin(), mechanical.end(), aActiveLayer ) != mechanical.end()
                 || aActiveLayer == F_Paste || aActiveLayer == B_Paste || aActiveLayer == F_Mask
                 || aActiveLayer == B_Mask || aActiveLayer == Edge_Cuts || aActiveLayer == Margin );

    std::vector<PCB_LAYER_ID> stack;

    auto add = [&]( PCB_LAYER_ID aLayer )
    {
        if( std::find( stack.begin(), stack.end(), aLayer ) == stack.end() )
            stack.push_back( aLayer );
    };

    for( LAYER_DRAWING_CLASS drawingClass : classes )
    {
        switch( drawingClass )
        {
        case LAYER_DRAWING_CLASS::TOP_OVERLAY: add( nearSilk ); break;
        case LAYER_DRAWING_CLASS::BOTTOM_OVERLAY: add( farSilk ); break;

        case LAYER_DRAWING_CLASS::CURRENT_LAYER:
            if( isActiveKnown )
                add( aActiveLayer );

            break;

        case LAYER_DRAWING_CLASS::SIGNAL_LAYERS:
            for( PCB_LAYER_ID layer : copper )
            {
                if( !aPlaneLayers.test( layer ) )
                    add( layer );
            }

            break;

        case LAYER_DRAWING_CLASS::INTERNAL_PLANE_LAYERS:
            for( PCB_LAYER_ID layer : copper )
            {
                if( aPlaneLayers.test( layer ) )
                    add( layer );
            }

            break;

        case LAYER_DRAWING_CLASS::TOP_PASTE: add( aIsFlipped ? B_Paste : F_Paste ); break;
        case LAYER_DRAWING_CLASS::BOTTOM_PASTE: add( aIsFlipped ? F_Paste : B_Paste ); break;
        case LAYER_DRAWING_CLASS::TOP_SOLDER_MASK: add( aIsFlipped ? B_Mask : F_Mask ); break;
        case LAYER_DRAWING_CLASS::BOTTOM_SOLDER_MASK: add( aIsFlipped ? F_Mask : B_Mask ); break;

        case LAYER_DRAWING_CLASS::KEEP_OUT_LAYER:
            add( Edge_Cuts );
            add( Margin );
            break;

        case LAYER_DRAWING_CLASS::MECHANICAL_LAYERS:
            for( PCB_LAYER_ID layer : mechanical )
                add( layer );

            break;

        default: break;
        }
    }

    return stack;
}


std::vector<int> StackLayerGroup( PCB_LAYER_ID aLayer )
{
    if( !IsCopperLayer( aLayer ) )
    {
        // The user layers, Edge.Cuts and the margin carry a point sub-layer as well
        const bool isUserLayer = aLayer == Edge_Cuts || aLayer == Margin || aLayer == Dwgs_User || aLayer == Cmts_User
                                 || aLayer == Eco1_User || aLayer == Eco2_User || aLayer >= User_1;

        if( isUserLayer )
            return { aLayer, ZONE_LAYER_FOR( aLayer ), POINT_LAYER_FOR( aLayer ) };

        return { aLayer, ZONE_LAYER_FOR( aLayer ) };
    }

    std::vector<int> group;

    // The outer layers' pad net names draw just above them
    if( aLayer == F_Cu )
        group.push_back( LAYER_PAD_FR_NETNAMES );
    else if( aLayer == B_Cu )
        group.push_back( LAYER_PAD_BK_NETNAMES );

    group.push_back( NETNAMES_LAYER_INDEX( aLayer ) );
    group.push_back( PAD_COPPER_LAYER_FOR( aLayer ) );
    group.push_back( VIA_COPPER_LAYER_FOR( aLayer ) );
    group.push_back( CLEARANCE_LAYER_FOR( aLayer ) );

    // The front copper's point layer is drawn with the overlays, where KiCad keeps it
    if( aLayer != F_Cu )
        group.push_back( POINT_LAYER_FOR( aLayer ) );

    group.push_back( aLayer );
    group.push_back( ZONE_LAYER_FOR( aLayer ) );
    return group;
}


std::vector<int> StackDrawOrder( int aCopperLayerCount, PCB_LAYER_ID aActiveLayer, bool aIsFlipped, int aSetting,
                                 const std::vector<LAYER_DRAWING_CLASS>& aClassOrder, const LSET& aPlaneLayers )
{
    if( !IsStackDrawOrderOn( aSetting ) )
        return {};

    std::vector<int> order;

    for( PCB_LAYER_ID layer :
         StackLayersNearestFirst( aCopperLayerCount, aActiveLayer, aIsFlipped, aClassOrder, aPlaneLayers ) )
    {
        for( int viewLayer : StackLayerGroup( layer ) )
            order.push_back( viewLayer );
    }

    return order;
}

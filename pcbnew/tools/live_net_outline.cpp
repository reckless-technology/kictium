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

#include "live_net_outline.h"

#include <chrono>

#include <board.h>
#include <base_units.h>
#include <board_connected_item.h>
#include <connectivity/connectivity_data.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/shape_line_chain.h>
#include <layer_ids.h>
#include <view/view.h>
#include <zone.h>

#include "live_highlight_ramp.h"


void LIVE_NET_OUTLINE::SetNet( const BOARD* aBoard, int aNetCode )
{
    m_shapes.clear();
    m_vertexCount = 0;
    m_netCode = aNetCode;
    m_board = aBoard;

    if( !aBoard || aNetCode < 0 )
        return;

    const std::vector<KICAD_T> types = { PCB_TRACE_T, PCB_ARC_T, PCB_VIA_T, PCB_PAD_T, PCB_ZONE_T };

    for( const BOARD_CONNECTED_ITEM* item : aBoard->GetConnectivity()->GetNetItems( aNetCode, types ) )
    {
        const LSET copper = item->GetLayerSet() & LSET::AllCuMask();

        if( copper.none() )
            continue;

        if( item->Type() == PCB_ZONE_T )
        {
            // The zone's own outline, one shape for all its layers: the filled copper has thousands of vertices on a
            // board with a plane, and an outline of every island and every hole of it would be most of the net's cost
            const ZONE* zone = static_cast<const ZONE*>( item );

            if( !zone->Outline() || zone->Outline()->OutlineCount() == 0 )
                continue;

            SHAPE shape;
            shape.m_shape = *zone->Outline();
            shape.m_shape.Simplify();
            shape.m_box = shape.m_shape.BBox();
            shape.m_layers = copper;
            m_shapes.push_back( std::move( shape ) );
            continue;
        }

        SHAPE shape;

        item->TransformShapeToPolygon( shape.m_shape, copper.Seq().front(), 0, ARC_LOW_DEF, ERROR_INSIDE );

        if( shape.m_shape.OutlineCount() == 0 )
            continue;

        shape.m_box = shape.m_shape.BBox();
        shape.m_layers = copper;
        m_shapes.push_back( std::move( shape ) );
    }

    for( const SHAPE& shape : m_shapes )
        m_vertexCount += shape.m_shape.FullPointCount();
}


const BOX2I LIVE_NET_OUTLINE::ViewBBox() const
{
    BOX2I everything;
    everything.SetMaximum();
    return everything;
}


std::vector<int> LIVE_NET_OUTLINE::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


double LIVE_NET_OUTLINE::ViewGetLOD( int aLayer [[maybe_unused]], const KIGFX::VIEW* aView [[maybe_unused]] ) const
{
    return m_shapes.empty() || m_level <= 0.0 ? LOD_HIDE : LOD_SHOW;
}


void LIVE_NET_OUTLINE::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    if( m_shapes.empty() || m_level <= 0.0 )
        return;

    const auto drawStart = std::chrono::steady_clock::now();

    KIGFX::GAL* gal = aView->GetGAL();

    const double pixel = std::abs( aView->ToWorld( VECTOR2D( 1.0, 1.0 ), false ).x );
    const BOX2D  viewport = aView->GetViewport();

    const KIGFX::COLOR4D casing = LiveHighlightCasingColor( m_outlineColor ).WithAlpha( m_level );
    const KIGFX::COLOR4D outline = m_outlineColor.WithAlpha( m_level );

    std::vector<const SHAPE*> visible;

    for( const SHAPE& shape : m_shapes )
    {
        if( !viewport.Intersects( BOX2D( shape.m_box.GetPosition(), shape.m_box.GetSize() ) ) )
            continue;

        bool isShown = false;

        for( PCB_LAYER_ID layer : shape.m_layers )
            isShown |= aView->IsLayerVisible( layer );

        if( isShown )
            visible.push_back( &shape );
    }

    gal->SetIsFill( false );
    gal->SetIsStroke( true );

    // The casing, wider, first and the outline nearer, so that the outline sits in the middle of the casing. Overlay
    // items at one depth are ordered differently by the canvases (#122), so the two get a depth each.
    KIGFX::GAL_SCOPED_ATTRS scopedAttrs( *gal, KIGFX::GAL_SCOPED_ATTRS::LAYER_DEPTH );

    for( int pass = 0; pass < 2; ++pass )
    {
        gal->SetStrokeColor( pass == 0 ? casing : outline );
        gal->SetLineWidth( static_cast<float>( pixel * ( pass == 0 ? CASING_PIXELS : OUTLINE_PIXELS ) ) );

        if( pass == 1 )
            gal->AdvanceDepth();

        for( const SHAPE* shape : visible )
        {
            for( int index = 0; index < shape->m_shape.OutlineCount(); ++index )
            {
                for( int ring = 0; ring < shape->m_shape.HoleCount( index ) + 1; ++ring )
                {
                    gal->DrawPolyline( ring == 0 ? shape->m_shape.COutline( index )
                                                 : shape->m_shape.CHole( index, ring - 1 ) );
                }
            }
        }
    }

    m_drawMicroseconds +=
            std::chrono::duration_cast<std::chrono::microseconds>( std::chrono::steady_clock::now() - drawStart )
                    .count();
    ++m_drawCount;
}

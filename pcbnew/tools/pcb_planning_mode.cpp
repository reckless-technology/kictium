/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "pcb_planning_mode.h"

#include <algorithm>
#include <cmath>

#include <board.h>
#include <footprint.h>
#include <gal/graphics_abstraction_layer.h>
#include <pad.h>
#include <pcb_track.h>
#include <view/view.h>


namespace
{
bool g_planningModeActive = false;
} // namespace


bool PlanningModeActive()
{
    return g_planningModeActive;
}


bool PlanningModeInactive()
{
    return !g_planningModeActive;
}


void SetPlanningModeActive( bool aActive )
{
    g_planningModeActive = aActive;
}


LSET PlanningModeLayers( const LSET& aEnabled )
{
    LSET layers =
            LSET( { Edge_Cuts, Margin, Dwgs_User, Cmts_User, Eco1_User, Eco2_User } ) | LSET::UserDefinedLayersMask();

    return layers & aEnabled;
}


PLANNING_COLORS PlanningModeColors()
{
    // The canvas draws this view layer at about half strength over a mid gray (a measured 0.5 * color + 45 per channel
    // of 255), so the colors are set apart further than the picture needs: on screen the region comes out at relative
    // luminance 0.38 (9 against the black canvas) and the ghosts at 0.03 (5.6 against the region). Pale green and
    // black read the same to a viewer who cannot tell hues apart, because only the luminance differs.
    return { KIGFX::COLOR4D( 200 / 255.0, 1.0, 200 / 255.0, 1.0 ), KIGFX::COLOR4D( 0.0, 0.0, 0.0, 1.0 ) };
}


double RelativeLuminance( const KIGFX::COLOR4D& aColor )
{
    auto linear = []( double aChannel )
    {
        return aChannel <= 0.04045 ? aChannel / 12.92 : std::pow( ( aChannel + 0.055 ) / 1.055, 2.4 );
    };

    return 0.2126 * linear( aColor.r ) + 0.7152 * linear( aColor.g ) + 0.0722 * linear( aColor.b );
}


PCB_PLANNING_ITEM::PCB_PLANNING_ITEM( BOARD* aBoard ) :
        EDA_ITEM( NOT_USED ),
        m_board( aBoard )
{
}


std::vector<int> PCB_PLANNING_ITEM::ViewGetLayers() const
{
    return { LAYER_DRAWINGSHEET };
}


void PCB_PLANNING_ITEM::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    KIGFX::GAL*           gal = aView->GetGAL();
    const PLANNING_COLORS colors = PlanningModeColors();

    SHAPE_POLY_SET region;

    if( m_board->GetBoardPolygonOutlines( region, false ) && !region.IsEmpty() )
    {
        gal->SetIsStroke( false );
        gal->SetIsFill( true );
        gal->SetFillColor( colors.m_region );
        gal->DrawPolygon( region );
    }

    // Ghosts: what the board holds, drawn dark on the region. Each step nearer than the one before, because primitives
    // at one depth do not draw over each other
    gal->AdvanceDepth();
    gal->SetIsFill( true );
    gal->SetIsStroke( false );
    gal->SetFillColor( colors.m_ghost );

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            const BOX2I box = pad->GetBoundingBox();
            gal->DrawRectangle( box.GetOrigin(), box.GetEnd() );
        }
    }

    gal->AdvanceDepth();
    gal->SetIsFill( false );
    gal->SetIsStroke( true );
    gal->SetStrokeColor( colors.m_ghost );
    gal->SetLineWidth( pcbIUScale.mmToIU( 0.15 ) );

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        const BOX2I box = footprint->GetBoundingBox( false );
        gal->DrawRectangle( box.GetOrigin(), box.GetEnd() );
    }

    for( PCB_TRACK* track : m_board->Tracks() )
    {
        if( track->Type() == PCB_VIA_T )
        {
            gal->SetIsFill( true );
            gal->SetIsStroke( false );
            gal->SetFillColor( colors.m_ghost );
            gal->AdvanceDepth();
            gal->DrawCircle( track->GetPosition(), track->GetWidth() / 2 );
            gal->SetIsFill( false );
            gal->SetIsStroke( true );
        }
        else
        {
            gal->SetIsFill( true );
            gal->SetIsStroke( false );
            gal->SetFillColor( colors.m_ghost );
            gal->DrawSegment( track->GetStart(), track->GetEnd(), track->GetWidth() );
            gal->SetIsFill( false );
            gal->SetIsStroke( true );
        }
    }
}


PCB_PLANNING_VIEW::PCB_PLANNING_VIEW( BOARD* aBoard, KIGFX::VIEW* aView ) :
        m_board( aBoard ),
        m_view( aView ),
        m_item( aBoard )
{
    m_board->AddListener( this );
    m_view->Add( &m_item );
}


PCB_PLANNING_VIEW::~PCB_PLANNING_VIEW()
{
    m_view->Remove( &m_item );
    m_board->RemoveListener( this );
}


void PCB_PLANNING_VIEW::Reattach()
{
    m_view->Remove( &m_item );
    m_view->Add( &m_item );
}


void PCB_PLANNING_VIEW::redraw()
{
    m_view->Update( &m_item );
}

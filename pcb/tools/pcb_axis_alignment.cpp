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

#include "pcb_axis_alignment.h"

#include <algorithm>
#include <cstdlib>
#include <limits>

#include <board.h>
#include <footprint.h>
#include <gal/graphics_abstraction_layer.h>
#include <layer_ids.h>
#include <lset.h>
#include <pad.h>
#include <pcb_base_edit_frame.h>
#include <render_settings.h>
#include <pcb_track.h>
#include <view/view.h>
#include <pcb_painter.h>


AXIS_ALIGNMENT AlignToAxes( const VECTOR2I& aPoint, const std::vector<AXIS_HOTSPOT>& aHotspots, int aRange )
{
    AXIS_ALIGNMENT alignment;
    alignment.position = aPoint;

    if( aRange <= 0 )
        return alignment;

    int64_t bestXDistance = std::numeric_limits<int64_t>::max();
    int64_t bestYDistance = std::numeric_limits<int64_t>::max();

    for( const AXIS_HOTSPOT& hotspot : aHotspots )
    {
        const int64_t xDistance = std::abs( static_cast<int64_t>( hotspot.position.x ) - aPoint.x );
        const int64_t yDistance = std::abs( static_cast<int64_t>( hotspot.position.y ) - aPoint.y );

        if( xDistance <= aRange && xDistance < bestXDistance )
        {
            bestXDistance = xDistance;
            alignment.xHotspot = hotspot;
        }

        if( yDistance <= aRange && yDistance < bestYDistance )
        {
            bestYDistance = yDistance;
            alignment.yHotspot = hotspot;
        }
    }

    if( alignment.xHotspot )
        alignment.position.x = alignment.xHotspot->position.x;

    if( alignment.yHotspot )
        alignment.position.y = alignment.yHotspot->position.y;

    return alignment;
}


wxString AxisAlignmentStatusText( const AXIS_ALIGNMENT& aAlignment )
{
    wxString text;

    if( aAlignment.xHotspot )
        text = wxS( "[" ) + aAlignment.xHotspot->description + wxS( "]" );

    // One object that took both axes is named once
    if( aAlignment.yHotspot && !( aAlignment.xHotspot && *aAlignment.xHotspot == *aAlignment.yHotspot ) )
    {
        if( !text.IsEmpty() )
            text += wxS( " " );

        text += wxS( "[" ) + aAlignment.yHotspot->description + wxS( "]" );
    }

    return text;
}


std::vector<AXIS_HOTSPOT> CollectAxisHotspots( const BOARD&                                 aBoard,
                                               const std::unordered_set<const BOARD_ITEM*>& aMoving )
{
    std::vector<AXIS_HOTSPOT> hotspots;
    const LSET                visible = aBoard.GetVisibleLayers();

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( aMoving.count( footprint ) )
            continue;

        for( const PAD* pad : footprint->Pads() )
        {
            if( aMoving.count( pad ) || ( pad->GetLayerSet() & visible ).none() )
                continue;

            hotspots.push_back( { pad->GetPosition(), wxString::Format( wxS( "Pad %s-%s" ), footprint->GetReference(),
                                                                        pad->GetNumber() ) } );
        }
    }

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( aMoving.count( track ) || ( track->GetLayerSet() & visible ).none() )
            continue;

        if( track->Type() == PCB_VIA_T )
        {
            hotspots.push_back( { track->GetStart(), wxS( "Via" ) } );
        }
        else
        {
            hotspots.push_back( { track->GetStart(), wxS( "Track" ) } );
            hotspots.push_back( { track->GetEnd(), wxS( "Track" ) } );
        }
    }

    return hotspots;
}


KIGFX::COLOR4D AxisAlignmentColor( const KIGFX::COLOR4D& aBackground )
{
    using KIGFX::COLOR4D;

    return COLOR4D::ContrastRatio( COLOR4D::WHITE, aBackground )
                           >= COLOR4D::ContrastRatio( COLOR4D::BLACK, aBackground )
                   ? COLOR4D::WHITE
                   : COLOR4D::BLACK;
}


AXIS_ALIGNMENT_OVERLAY::AXIS_ALIGNMENT_OVERLAY() :
        EDA_ITEM( NOT_USED ),
        m_color( KIGFX::COLOR4D::WHITE )
{
}


void AXIS_ALIGNMENT_OVERLAY::Set( const AXIS_ALIGNMENT& aAlignment, const KIGFX::COLOR4D& aColor )
{
    m_alignment = aAlignment;
    m_color = aColor;
}


std::vector<int> AXIS_ALIGNMENT_OVERLAY::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


const BOX2I AXIS_ALIGNMENT_OVERLAY::ViewBBox() const
{
    BOX2I box;

    if( !m_alignment.IsAligned() )
        return box;

    box.SetOrigin( m_alignment.position );

    if( m_alignment.xHotspot )
        box.Merge( m_alignment.xHotspot->position );

    if( m_alignment.yHotspot )
        box.Merge( m_alignment.yHotspot->position );

    box.Inflate( 1000000 );

    return box;
}


void AXIS_ALIGNMENT_OVERLAY::ViewDraw( int, KIGFX::VIEW* aView ) const
{
    if( !m_alignment.IsAligned() )
        return;

    KIGFX::GAL& gal = *aView->GetGAL();

    // One screen pixel is a thin line at any zoom, and the ring is a few pixels across
    const double pixel = aView->ToWorld( 1.0 );

    gal.SetIsStroke( true );
    gal.SetIsFill( false );
    gal.SetStrokeColor( m_color );
    gal.SetLineWidth( pixel );

    if( m_alignment.xHotspot )
        gal.DrawLine( m_alignment.xHotspot->position, m_alignment.position );

    if( m_alignment.yHotspot )
        gal.DrawLine( m_alignment.yHotspot->position, m_alignment.position );

    gal.DrawCircle( m_alignment.position, 5.0 * pixel );
}


AXIS_ALIGNMENT_TRACKER::AXIS_ALIGNMENT_TRACKER( PCB_BASE_EDIT_FRAME* aFrame, KIGFX::VIEW* aView, const BOARD& aBoard,
                                                const std::unordered_set<const BOARD_ITEM*>& aMoving ) :
        m_frame( aFrame ),
        m_view( aView ),
        m_hotspots( CollectAxisHotspots( aBoard, aMoving ) )
{
}


AXIS_ALIGNMENT_TRACKER::~AXIS_ALIGNMENT_TRACKER()
{
    if( m_isOverlayInView )
        m_view->Remove( &m_overlay );

    if( !m_statusText.IsEmpty() )
        m_frame->DisplayToolMsg( wxEmptyString );
}


VECTOR2I AXIS_ALIGNMENT_TRACKER::Align( const VECTOR2I& aPoint )
{
    if( !m_frame->IsAxisAlignmentOn() )
    {
        Clear();
        return aPoint;
    }

    // Ten screen pixels, wherever the view is zoomed to
    const int range = std::max( 1, KiROUND( m_view->ToWorld( 10.0 ) ) );

    const AXIS_ALIGNMENT alignment = AlignToAxes( aPoint, m_hotspots, range );

    show( alignment );

    return alignment.position;
}


void AXIS_ALIGNMENT_TRACKER::Clear()
{
    AXIS_ALIGNMENT none;

    show( none );
}


void AXIS_ALIGNMENT_TRACKER::show( const AXIS_ALIGNMENT& aAlignment )
{
    const wxString text = AxisAlignmentStatusText( aAlignment );

    if( text != m_statusText )
    {
        m_statusText = text;
        m_frame->DisplayToolMsg( text );
    }

    if( !aAlignment.IsAligned() && !m_isOverlayInView )
        return;

    m_overlay.Set( aAlignment, AxisAlignmentColor( m_view->GetPainter()->GetSettings()->GetBackgroundColor() ) );

    if( !m_isOverlayInView )
    {
        m_view->Add( &m_overlay );
        m_isOverlayInView = true;
    }

    m_view->Update( &m_overlay, KIGFX::GEOMETRY );
}

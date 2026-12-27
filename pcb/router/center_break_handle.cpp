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

#include "center_break_handle.h"

#include <board.h>
#include <gal/graphics_abstraction_layer.h>
#include <gal/painter.h>
#include <layer_ids.h>
#include <netinfo.h>
#include <pcb_track.h>
#include <tool/selection.h>
#include <view/view.h>


bool CENTER_BREAK::IsOffered( const PCB_TRACK& aTrack, double aWorldPerPixel )
{
    if( aTrack.Type() != PCB_TRACE_T || aTrack.IsLocked() || aWorldPerPixel <= 0.0 )
        return false;

    const double length = VECTOR2D( aTrack.GetEnd() - aTrack.GetStart() ).EuclideanNorm();

    if( length / aWorldPerPixel < MIN_LENGTH_PX )
        return false;

    // A pair's tracks are dragged as a pair: a break of one would leave its partner behind
    const BOARD*        board = aTrack.GetBoard();
    const NETINFO_ITEM* net = aTrack.GetNet();

    if( board && net && net->GetNetCode() > 0 && const_cast<BOARD*>( board )->DpCoupledNet( net ) )
        return false;

    return true;
}


bool CENTER_BREAK::IsPressed( const PCB_TRACK& aTrack, const VECTOR2I& aPress, double aWorldPerPixel )
{
    if( !IsOffered( aTrack, aWorldPerPixel ) )
        return false;

    const VECTOR2D center = ( VECTOR2D( aTrack.GetStart() ) + VECTOR2D( aTrack.GetEnd() ) ) / 2.0;
    return ( VECTOR2D( aPress ) - center ).EuclideanNorm() <= PRESS_RADIUS_PX * aWorldPerPixel;
}


bool CENTER_BREAK::BreaksOnPress( const PCB_TRACK& aTrack, const std::optional<VECTOR2I>& aChosenPress,
                                  double aWorldPerPixel, bool aWasLocked )
{
    return aChosenPress && !aWasLocked && IsPressed( aTrack, *aChosenPress, aWorldPerPixel );
}


CENTER_BREAK_HANDLE_ITEM::CENTER_BREAK_HANDLE_ITEM() :
        EDA_ITEM( NOT_USED ),
        m_board( nullptr ),
        m_hasTrack( false ),
        m_selection( nullptr )
{
}


void CENTER_BREAK_HANDLE_ITEM::SetTrack( BOARD* aBoard, const KIID& aTrack, const SELECTION* aSelection )
{
    m_board = aBoard;
    m_track = aTrack;
    m_hasTrack = aBoard && aTrack != niluuid;
    m_selection = aSelection;
}


const PCB_TRACK* CENTER_BREAK_HANDLE_ITEM::Track() const
{
    // Read at the draw, not when the selection changed: a right-click on an unselected track selects it, which shows
    // this item, and only then marks the selection as a hover one
    if( !m_hasTrack || !m_board || ( m_selection && m_selection->IsHover() ) )
        return nullptr;

    const BOARD_ITEM* item = m_board->ResolveItem( m_track, true );

    if( !item || item->Type() != PCB_TRACE_T || !item->IsSelected() )
        return nullptr;

    return static_cast<const PCB_TRACK*>( item );
}


const BOX2I CENTER_BREAK_HANDLE_ITEM::ViewBBox() const
{
    if( const PCB_TRACK* track = Track() )
        return track->GetBoundingBox();

    BOX2I box;
    box.SetMaximum();
    return box;
}


std::vector<int> CENTER_BREAK_HANDLE_ITEM::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


void CENTER_BREAK_HANDLE_ITEM::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    const PCB_TRACK* track = Track();
    const double     worldPerPixel = aView->ToWorld( 1.0 );

    if( !track || !CENTER_BREAK::IsOffered( *track, worldPerPixel ) )
        return;

    // The point editor's handle colors, so the dot reads as a handle like its others
    KIGFX::GAL*             gal = aView->GetGAL();
    KIGFX::RENDER_SETTINGS* settings = aView->GetPainter()->GetSettings();
    KIGFX::COLOR4D          fill = settings->GetLayerColor( LAYER_AUX_ITEMS );

    if( gal->GetClearColor().Distance( fill ) < 0.5 )
        fill.Invert();

    // A dark ring around a light dot, a white ring around a dark one: #1a1a1a measured 5.1:1 against a selected track
    const KIGFX::COLOR4D ring = fill.GetBrightness() > 0.5
                                        ? KIGFX::COLOR4D( 0x1a / 255.0, 0x1a / 255.0, 0x1a / 255.0, 1.0 )
                                        : KIGFX::COLOR4D( 1.0, 1.0, 1.0, 1.0 );
    const VECTOR2D       center = ( VECTOR2D( track->GetStart() ) + VECTOR2D( track->GetEnd() ) ) / 2.0;
    const double         dotRadius = CENTER_BREAK::DOT_DIAMETER_PX * worldPerPixel / 2.0;
    const double         ringWidth = CENTER_BREAK::RING_WIDTH_PX * worldPerPixel;

    KIGFX::GAL_SCOPED_ATTRS scopedAttrs( *gal, KIGFX::GAL_SCOPED_ATTRS::ALL_ATTRS );
    gal->SetLayerDepth( gal->GetMinDepth() );

    // The ring's stroke is centered outside the dot, so it does not eat into the dot's light center
    gal->SetIsFill( false );
    gal->SetIsStroke( true );
    gal->SetStrokeColor( ring );
    gal->SetLineWidth( ringWidth );
    gal->DrawCircle( center, dotRadius + ringWidth / 2.0 );

    gal->SetIsFill( true );
    gal->SetIsStroke( false );
    gal->SetFillColor( fill );
    gal->DrawCircle( center, dotRadius );
}

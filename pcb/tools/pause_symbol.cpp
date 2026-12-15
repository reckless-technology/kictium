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

#include <tools/pause_symbol.h>

#include <algorithm>
#include <cmath>

#include <gal/color4d.h>
#include <gal/graphics_abstraction_layer.h>
#include <layer_ids.h>
#include <view/view.h>


PAUSE_SYMBOL::PAUSE_SYMBOL( KIGFX::VIEW* aView ) :
        EDA_ITEM( NOT_USED ),
        m_view( aView )
{
    m_view->Add( this );
}


PAUSE_SYMBOL::~PAUSE_SYMBOL()
{
    m_view->Remove( this );
}


std::vector<int> PAUSE_SYMBOL::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


void PAUSE_SYMBOL::Show()
{
    m_isShown = true;
    m_view->Update( this );
}


void PAUSE_SYMBOL::Hide()
{
    if( !m_isShown )
        return;

    m_isShown = false;
    m_view->Update( this );
}


bool PAUSE_SYMBOL::Contains( const VECTOR2D& aPoint ) const
{
    const double scale = m_view->GetGAL()->GetWorldScale();

    if( !m_isShown || scale <= 0.0 )
        return false;

    return ( aPoint - m_view->GetCenter() ).EuclideanNorm() <= DIAMETER_PIXELS / 2.0 / scale;
}


void PAUSE_SYMBOL::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    KIGFX::GAL*  gal = aView->GetGAL();
    const double scale = gal->GetWorldScale();

    if( !m_isShown || scale <= 0.0 )
        return;

    // A near-black disc under a white ring and two white bars with round ends. The bars read against the disc at over
    // 15 to 1, and the ring against any layer color. What is drawn later goes beneath what is drawn before at the same
    // place (AdvanceDepth), so the bars come first and the disc last.
    const KIGFX::COLOR4D ink( 1.0, 1.0, 1.0, 1.0 );
    const KIGFX::COLOR4D disc( 0.08, 0.08, 0.08, 0.95 );

    const VECTOR2D center = aView->GetCenter();
    const double   radius = DIAMETER_PIXELS / 2.0 / scale;
    const double   barWidth = radius * 0.26;
    const double   barHeight = radius * 0.9;
    const double   gap = radius * 0.2;

    KIGFX::GAL_SCOPED_ATTRS scopedAttrs( *gal, KIGFX::GAL_SCOPED_ATTRS::ALL_ATTRS );
    gal->SetLayerDepth( gal->GetMinDepth() );

    // a segment is drawn in the fill color
    gal->SetIsFill( true );
    gal->SetIsStroke( false );
    gal->SetFillColor( ink );

    for( const double side : { -1.0, 1.0 } )
    {
        const double x = center.x + side * ( gap / 2.0 + barWidth / 2.0 );

        gal->DrawSegment( VECTOR2D( x, center.y - ( barHeight - barWidth ) / 2.0 ),
                          VECTOR2D( x, center.y + ( barHeight - barWidth ) / 2.0 ), barWidth );
    }

    gal->AdvanceDepth();
    gal->SetIsFill( false );
    gal->SetIsStroke( true );
    gal->SetStrokeColor( ink );
    gal->SetLineWidth( radius * 0.06 );
    gal->DrawCircle( center, radius );

    gal->AdvanceDepth();
    gal->SetIsFill( true );
    gal->SetIsStroke( false );
    gal->SetFillColor( disc );
    gal->DrawCircle( center, radius );
}

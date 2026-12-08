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

#include "pcb_measure_tags.h"

#include <algorithm>
#include <cmath>

#include <font/text_attributes.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/eda_angle.h>
#include <layer_ids.h>
#include <math/util.h>
#include <gal/painter.h>
#include <render_settings.h>
#include <view/view.h>


namespace
{
/// The glyph size of a label and the width and gap of a line, in screen pixels
constexpr double GLYPH_HEIGHT = 10.0;
constexpr double LINE_WIDTH = 1.5;
constexpr double LABEL_PADDING = 3.0;
constexpr double CHARACTER_ADVANCE = 0.82;
constexpr double LABEL_LIFT = 12.0;
} // namespace


PCB_MEASURE_TAGS::PCB_MEASURE_TAGS() = default;


void PCB_MEASURE_TAGS::Add( const std::vector<MEASURE_TAG>& aTags )
{
    m_tags.insert( m_tags.end(), aTags.begin(), aTags.end() );
}


void PCB_MEASURE_TAGS::Clear()
{
    m_tags.clear();
}


const BOX2I PCB_MEASURE_TAGS::ViewBBox() const
{
    BOX2I bbox;
    bbox.SetMaximum();

    return bbox;
}


std::vector<int> PCB_MEASURE_TAGS::ViewGetLayers() const
{
    return { LAYER_GP_OVERLAY };
}


double PCB_MEASURE_TAGS::ViewGetLOD( int aLayer [[maybe_unused]], const KIGFX::VIEW* aView [[maybe_unused]] ) const
{
    return m_tags.empty() ? LOD_HIDE : LOD_SHOW;
}


void PCB_MEASURE_TAGS::ViewDraw( int aLayer [[maybe_unused]], KIGFX::VIEW* aView ) const
{
    if( m_tags.empty() )
        return;

    KIGFX::GAL*          gal = aView->GetGAL();
    const KIGFX::COLOR4D background = aView->GetPainter()->GetSettings()->GetBackgroundColor().WithAlpha( 1.0 );
    const EDA_UNITS      units = m_unitsProvider ? m_unitsProvider() : EDA_UNITS::MM;

    const MEASURE_TAG_COLORS colors = MeasureTagColors( background );
    const double             pixel = std::abs( aView->ToWorld( VECTOR2D( 1.0, 1.0 ), false ).x );

    KIGFX::GAL_SCOPED_ATTRS scopedAttributes( *gal, KIGFX::GAL_SCOPED_ATTRS::ALL_ATTRS );

    for( const MEASURE_TAG& tag : m_tags )
    {
        const KIGFX::COLOR4D color = tag.kind == MEASURE_TAG::KIND::LINE ? colors.line : colors.dimension;

        gal->SetIsFill( false );
        gal->SetIsStroke( true );
        gal->SetStrokeColor( color );
        gal->SetLineWidth( static_cast<float>( LINE_WIDTH * pixel ) );
        gal->DrawLine( VECTOR2D( tag.start ), VECTOR2D( tag.end ) );

        // The ends of the line, so that a zero-length tag still shows
        gal->SetIsFill( true );
        gal->SetFillColor( color );
        gal->DrawCircle( VECTOR2D( tag.start ), 3.0 * pixel );
        gal->DrawCircle( VECTOR2D( tag.end ), 3.0 * pixel );

        const wxString text = BuildMeasureTagText( tag, units );
        const double   glyph = GLYPH_HEIGHT * pixel;
        const double   width = text.length() * CHARACTER_ADVANCE * GLYPH_HEIGHT * pixel;
        const VECTOR2D middle = ( VECTOR2D( tag.start ) + VECTOR2D( tag.end ) ) / 2.0;

        // The dimension tags' labels sit above the middle of their lines and the line tag's below its own, centered,
        // on a plate of the background's color, so that the three do not cover one another
        const double   plateHeight = GLYPH_HEIGHT * 1.4 + 2.0 * LABEL_PADDING;
        const double   plateTop = tag.kind == MEASURE_TAG::KIND::LINE ? LABEL_LIFT - LABEL_PADDING
                                                                      : -LABEL_LIFT - plateHeight + LABEL_PADDING;
        const VECTOR2D topLeft( middle.x - width / 2.0 - LABEL_PADDING * pixel, middle.y + plateTop * pixel );
        const VECTOR2D bottomRight( middle.x + width / 2.0 + LABEL_PADDING * pixel,
                                    middle.y + ( plateTop + plateHeight ) * pixel );

        gal->AdvanceDepth();
        gal->SetIsFill( true );
        gal->SetIsStroke( true );
        gal->SetLineWidth( static_cast<float>( pixel ) );
        gal->SetFillColor( background.WithAlpha( 1.0 ) );
        gal->SetStrokeColor( color );
        gal->DrawRectangle( topLeft, bottomRight );

        gal->AdvanceDepth();
        gal->ResetTextAttributes();
        gal->SetGlyphSize( VECTOR2I( KiROUND( glyph ), KiROUND( glyph ) ) );
        gal->SetHorizontalJustify( GR_TEXT_H_ALIGN_LEFT );
        gal->SetVerticalJustify( GR_TEXT_V_ALIGN_TOP );
        gal->SetFontBold( false );
        gal->SetStrokeColor( color );
        gal->SetFillColor( color );

        const VECTOR2D at( middle.x - width / 2.0, topLeft.y + LABEL_PADDING * pixel );

        gal->BitmapText( text, VECTOR2I( KiROUND( at.x ), KiROUND( at.y ) ), ANGLE_HORIZONTAL );
        gal->ResetTextAttributes();
    }
}

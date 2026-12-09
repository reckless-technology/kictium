/*
 * This program source code file is part of KICAD, a free EDA CAD application.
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

#include <preview_items/preview_utils.h>
#include <gal/graphics_abstraction_layer.h>
#include <base_units.h>
#include <gal/painter.h>
#include <view/view.h>
#include <gal/hidpi_gl_canvas.h>
#include <callback_gal.h>
#include <font/font.h>
#include <font/fontconfig.h>

#include <string>
#include <vector>

double KIGFX::PREVIEW::PreviewOverlayDeemphAlpha( bool aDeemph )
{
    return aDeemph ? 0.5 : 1.0;
}


wxString KIGFX::PREVIEW::DimensionLabel( const wxString& prefix, double aVal, const EDA_IU_SCALE& aIuScale,
                                         EDA_UNITS aUnits, bool aIncludeUnits )
{
    wxString str;

    if( prefix.size() )
        str << prefix << ": ";

    wxString fmtStr;

    // show a sane precision for the preview, which doesn't need to be accurate down to the
    // nanometre
    switch( aUnits )
    {
    case EDA_UNITS::UM: fmtStr = wxT( "%.0f" ); break;          // 1um
    case EDA_UNITS::MM: fmtStr = wxT( "%.3f" ); break;          // 1um
    case EDA_UNITS::CM: fmtStr = wxT( "%.4f" ); break;          // 1um
    case EDA_UNITS::MILS: fmtStr = wxT( "%.1f" ); break;        // 0.1mil
    case EDA_UNITS::INCH: fmtStr = wxT( "%.4f" ); break;        // 0.1mil
    case EDA_UNITS::DEGREES: fmtStr = wxT( "%.1f" ); break;     // 0.1deg
    case EDA_UNITS::PERCENT: fmtStr = wxT( "%.1f" ); break;     // 0.1%
    case EDA_UNITS::FS: fmtStr = wxT( "%.4f" ); break;          // 0.0001ps
    case EDA_UNITS::PS: fmtStr = wxT( "%.3f" ); break;          // 0.001ps
    case EDA_UNITS::PS_PER_INCH: fmtStr = wxT( "%.3f" ); break; // 0.001ps/in
    case EDA_UNITS::PS_PER_CM: fmtStr = wxT( "%.3f" ); break;   // 0.001ps/cm
    case EDA_UNITS::PS_PER_MM: fmtStr = wxT( "%.3f" ); break;   // 0.001ps/mm
    case EDA_UNITS::UNSCALED: fmtStr = wxT( "%f" ); break;
    }

    str << wxString::Format( fmtStr, EDA_UNIT_UTILS::UI::ToUserUnit( aIuScale, aUnits, aVal ) );

    if( aIncludeUnits )
        str << EDA_UNIT_UTILS::GetText( aUnits );

    return str;
}


KIGFX::PREVIEW::TEXT_DIMS KIGFX::PREVIEW::GetConstantGlyphHeight( KIGFX::GAL* aGal, int aRelativeSize )
{
    constexpr double aspectRatio = 1.0;
    constexpr double hdpiSizes[] = { 7, 8, 9, 11, 13, 14, 16 };
    constexpr double sizes[] = { 8, 10, 12, 14, 15, 16, 18 };

    double height;
    double thicknessFactor;
    double shadowFactor;
    double linePitchFactor;

    HIDPI_GL_CANVAS* canvas = dynamic_cast<HIDPI_GL_CANVAS*>( aGal );

    if( canvas && canvas->GetScaleFactor() > 1 )
    {
        height = hdpiSizes[3 + aRelativeSize];
        thicknessFactor = 0.15;
        shadowFactor = 0.10;
        linePitchFactor = 1.7;
    }
    else
    {
        height = sizes[3 + aRelativeSize];
        thicknessFactor = 0.20;
        shadowFactor = 0.15;
        linePitchFactor = 1.9;
    }

    height /= aGal->GetWorldScale();

    TEXT_DIMS textDims;

    textDims.GlyphSize = VECTOR2I( height * aspectRatio, height );
    textDims.StrokeWidth = height * thicknessFactor;
    textDims.ShadowWidth = height * shadowFactor;
    textDims.LinePitch = height * linePitchFactor;

    return textDims;
}


KIGFX::COLOR4D KIGFX::PREVIEW::GetShadowColor( const KIGFX::COLOR4D& aColor )
{
    if( aColor.GetBrightness() > 0.5 )
        return COLOR4D::BLACK;
    else
        return COLOR4D::WHITE;
}


#ifdef KICAD_HOUSE_FONTS
namespace
{
// The face the house build's bitmap font is drawn from, as an outline font in bold, or nullptr if it is not installed.
// A family fontconfig lacks would come back as some other face, so the family is looked for first.
KIFONT::FONT* houseLabelFont()
{
    static KIFONT::FONT* const font = []() -> KIFONT::FONT*
    {
        const wxString           family = wxS( "Monaspace Xenon" );
        std::vector<std::string> families;
        Fontconfig()->ListFonts( families, std::string() );

        for( const std::string& installed : families )
        {
            if( wxString::FromUTF8( installed ) == family )
            {
                KIFONT::FONT* bold = KIFONT::FONT::GetFont( family, true, false );
                return bold && bold->IsOutline() ? bold : nullptr;
            }
        }

        return nullptr;
    }();

    return font;
}
} // namespace
#endif


KIFONT::FONT* KIGFX::PREVIEW::GetLabelFont( KIGFX::GAL* aGal )
{
    // The bold face, whose weight is nearest the stroke font's at these sizes
    if( KIFONT::FONT* overlayFont = aGal->GetOverlayFont( true ) )
        return overlayFont;

#ifdef KICAD_HOUSE_FONTS
    // The labels need a drop shadow, which the bitmap font cannot draw, so they take its face as outlines
    if( KIFONT::FONT* houseFont = houseLabelFont() )
        return houseFont;
#endif

    return KIFONT::FONT::GetFont();
}


void KIGFX::PREVIEW::DrawLabel( KIGFX::GAL* aGal, KIFONT::FONT* aFont, const wxString& aText, const VECTOR2D& aPosition,
                                const TEXT_ATTRIBUTES& aAttrs, double aShadowWidth )
{
    if( !aFont->IsOutline() )
    {
        aFont->Draw( aGal, aText, aPosition, aAttrs, KIFONT::METRICS::Default() );
        return;
    }

    GAL_SCOPED_ATTRS scopedAttrs( *aGal, GAL_SCOPED_ATTRS::STROKE_FILL );

    if( aShadowWidth > 0.0 )
    {
        // An outline stroked twice the shadow's width reaches the shadow's width beyond the glyph
        KIGFX::GAL_DISPLAY_OPTIONS noOptions;
        CALLBACK_GAL               outlineGal(
                noOptions,
                [&]( const VECTOR2I& aPt1, const VECTOR2I& aPt2 )
                {
                    aGal->DrawLine( aPt1, aPt2 );
                },
                [&]( const SHAPE_LINE_CHAIN& aPoly )
                {
                    aGal->DrawPolygon( aPoly );
                } );

        aGal->SetLineWidth( 2.0 * aShadowWidth );
        aGal->SetIsFill( false );
        aGal->SetIsStroke( true );
        aFont->Draw( &outlineGal, aText, aPosition, aAttrs, KIFONT::METRICS::Default() );
    }
    else
    {
        aGal->SetFillColor( aGal->GetStrokeColor() );
        aGal->SetIsFill( true );
        aGal->SetIsStroke( false );
        aFont->Draw( aGal, aText, aPosition, aAttrs, KIFONT::METRICS::Default() );
    }
}


void KIGFX::PREVIEW::DrawTextNextToCursor( KIGFX::VIEW* aView, const VECTOR2D& aCursorPos,
                                           const VECTOR2D& aTextQuadrant, const wxArrayString& aStrings,
                                           bool aDrawingDropShadows )
{
    KIGFX::GAL* gal = aView->GetGAL();

    GAL_SCOPED_ATTRS settings( *gal, GAL_SCOPED_ATTRS::STROKE_FILL );

    KIFONT::FONT* font = GetLabelFont( gal );

    // constant text size on screen
    TEXT_DIMS       textDims = GetConstantGlyphHeight( gal );
    TEXT_ATTRIBUTES textAttrs;

    // radius string goes on the right of the cursor centre line with a small horizontal
    // offset (enough to keep clear of a system cursor if present)
    VECTOR2D textPos = aCursorPos;

    bool viewFlipped = gal->IsFlippedX();

    // if the text goes above the cursor, shift it up
    if( aTextQuadrant.y > 0 )
        textPos.y -= textDims.LinePitch * ( aStrings.size() + 1 );

    if( aTextQuadrant.x < 0 )
    {
        if( viewFlipped )
            textAttrs.m_Halign = GR_TEXT_H_ALIGN_RIGHT;
        else
            textAttrs.m_Halign = GR_TEXT_H_ALIGN_LEFT;

        textPos.x += 15.0 / gal->GetWorldScale();
    }
    else
    {
        if( viewFlipped )
            textAttrs.m_Halign = GR_TEXT_H_ALIGN_LEFT;
        else
            textAttrs.m_Halign = GR_TEXT_H_ALIGN_RIGHT;

        textPos.x -= 15.0 / gal->GetWorldScale();
    }

    // text is left (or right) aligned, so a shadow text need a small offset to be draw
    // around the basic text
    // An outline face's shadow surrounds the glyphs evenly, so it needs no offset
    int shadowXoffset = aDrawingDropShadows && !font->IsOutline() ? textDims.ShadowWidth : 0;

    // Due to the fact a shadow text is drawn left or right aligned,
    // it needs an offset = shadowWidth/2 to be drawn at the same place as normal text
    // But for some reason we need to slightly modify this offset
    // for a better look for KiCad font (better alignment of shadow shape)
    const float adjust = 1.2f; // Value chosen after tests
    shadowXoffset *= adjust;

    if( ( textAttrs.m_Halign == GR_TEXT_H_ALIGN_LEFT ) != viewFlipped )
        textPos.x -= shadowXoffset;
    else
        textPos.x += shadowXoffset;

    gal->SetStrokeColor( aView->GetPainter()->GetSettings()->GetLayerColor( LAYER_AUX_ITEMS ) );
    textAttrs.m_Mirrored = viewFlipped; // Prevent text flipping when view is flipped
    textAttrs.m_Size = textDims.GlyphSize;
    textAttrs.m_StrokeWidth = textDims.StrokeWidth;
    gal->SetIsFill( false );
    gal->SetIsStroke( true );

    if( aDrawingDropShadows )
    {
        textAttrs.m_StrokeWidth = textDims.StrokeWidth + ( 2 * textDims.ShadowWidth );
        gal->SetStrokeColor( GetShadowColor( gal->GetStrokeColor() ) );
    }

    // write strings top-to-bottom
    for( const wxString& str : aStrings )
    {
        textPos.y += textDims.LinePitch;
        DrawLabel( gal, font, str, textPos, textAttrs, aDrawingDropShadows ? textDims.ShadowWidth : 0.0 );
    }
}

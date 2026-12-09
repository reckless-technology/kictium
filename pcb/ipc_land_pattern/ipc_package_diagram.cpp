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

#include "ipc_package_diagram.h"

#include <algorithm>
#include <cmath>

#include <wx/dcbuffer.h>
#include <wx/settings.h>

using namespace IPC7351;

namespace
{

wxColour blend( const wxColour& aFirst, const wxColour& aSecond, double aWeightOfFirst )
{
    auto mix = []( int a, int b, double w )
    {
        return static_cast<unsigned char>( std::lround( a * w + b * ( 1.0 - w ) ) );
    };

    return wxColour( mix( aFirst.Red(), aSecond.Red(), aWeightOfFirst ),
                     mix( aFirst.Green(), aSecond.Green(), aWeightOfFirst ),
                     mix( aFirst.Blue(), aSecond.Blue(), aWeightOfFirst ) );
}


/// Draws in a 100 by 100 box fitted into the panel.
class DIAGRAM_PEN
{
public:
    DIAGRAM_PEN( wxDC& aDc, const wxSize& aSize ) :
            m_dc( aDc )
    {
        m_text = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT );
        m_background = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW );
        m_body = blend( m_text, m_background, 0.18 );
        m_lead = blend( m_text, m_background, 0.62 );
        m_pad = blend( m_text, m_background, 0.78 );
        m_guide = blend( m_text, m_background, 0.45 );

        m_scale = std::min( aSize.GetWidth(), aSize.GetHeight() ) / 100.0;
        m_originX = ( aSize.GetWidth() - 100.0 * m_scale ) / 2.0;
        m_originY = ( aSize.GetHeight() - 100.0 * m_scale ) / 2.0;
    }

    wxPoint at( double aX, double aY ) const
    {
        return wxPoint( static_cast<int>( std::lround( m_originX + aX * m_scale ) ),
                        static_cast<int>( std::lround( m_originY + aY * m_scale ) ) );
    }

    void rect( double aX0, double aY0, double aX1, double aY1, const wxColour& aFill, int aWidth = 1 )
    {
        m_dc.SetPen( wxPen( m_text, aWidth ) );
        m_dc.SetBrush( wxBrush( aFill ) );

        const wxPoint a = at( aX0, aY0 );
        const wxPoint b = at( aX1, aY1 );
        m_dc.DrawRectangle( a.x, a.y, b.x - a.x, b.y - a.y );
    }

    void line( double aX0, double aY0, double aX1, double aY1, const wxColour& aColour, int aWidth = 1 )
    {
        m_dc.SetPen( wxPen( aColour, aWidth ) );
        m_dc.DrawLine( at( aX0, aY0 ), at( aX1, aY1 ) );
    }

    /// A dimension: a line with a tick at each end and a letter beside it
    void dimension( double aX0, double aY0, double aX1, double aY1, const wxString& aLetter, double aLabelDx,
                    double aLabelDy )
    {
        line( aX0, aY0, aX1, aY1, m_text, 2 );

        const bool horizontal = std::abs( aY1 - aY0 ) < 1e-9;

        if( horizontal )
        {
            line( aX0, aY0 - 2.5, aX0, aY0 + 2.5, m_text, 2 );
            line( aX1, aY1 - 2.5, aX1, aY1 + 2.5, m_text, 2 );
        }
        else
        {
            line( aX0 - 2.5, aY0, aX0 + 2.5, aY0, m_text, 2 );
            line( aX1 - 2.5, aY1, aX1 + 2.5, aY1, m_text, 2 );
        }

        label( ( aX0 + aX1 ) / 2.0 + aLabelDx, ( aY0 + aY1 ) / 2.0 + aLabelDy, aLetter );
    }

    /// A guide line from a feature out to its dimension
    void guide( double aX0, double aY0, double aX1, double aY1 )
    {
        m_dc.SetPen( wxPen( m_guide, 1, wxPENSTYLE_SHORT_DASH ) );
        m_dc.DrawLine( at( aX0, aY0 ), at( aX1, aY1 ) );
    }

    void label( double aX, double aY, const wxString& aText )
    {
        wxFont font = m_dc.GetFont();
        font.SetWeight( wxFONTWEIGHT_BOLD );
        font.SetPointSize( std::max( 9, static_cast<int>( std::lround( m_scale * 4.2 ) ) ) );
        m_dc.SetFont( font );
        m_dc.SetTextForeground( m_text );

        const wxSize  extent = m_dc.GetTextExtent( aText );
        const wxPoint where = at( aX, aY );

        m_dc.SetPen( *wxTRANSPARENT_PEN );
        m_dc.SetBrush( wxBrush( m_background ) );
        m_dc.DrawRectangle( where.x - extent.x / 2 - 1, where.y - extent.y / 2, extent.x + 2, extent.y );
        m_dc.DrawText( aText, where.x - extent.x / 2, where.y - extent.y / 2 );
    }

    wxDC&    m_dc;
    wxColour m_text, m_background, m_body, m_lead, m_pad, m_guide;
    double   m_scale = 1.0;
    double   m_originX = 0.0;
    double   m_originY = 0.0;
};


void drawChip( DIAGRAM_PEN& aPen, bool aLabels )
{
    aPen.rect( 16, 38, 84, 62, aPen.m_body );
    aPen.rect( 16, 38, 30, 62, aPen.m_pad );
    aPen.rect( 70, 38, 84, 62, aPen.m_pad );

    if( !aLabels )
        return;

    aPen.guide( 16, 62, 16, 80 );
    aPen.guide( 84, 62, 84, 80 );
    aPen.dimension( 16, 76, 84, 76, wxS( "L" ), 0, 0 );

    aPen.guide( 84, 38, 94, 38 );
    aPen.guide( 84, 62, 94, 62 );
    aPen.dimension( 92, 38, 92, 62, wxS( "W" ), 4, 0 );

    aPen.guide( 16, 38, 16, 24 );
    aPen.guide( 30, 38, 30, 24 );
    aPen.dimension( 16, 28, 30, 28, wxS( "T" ), 0, -6 );
}


void drawGullWing( DIAGRAM_PEN& aPen, bool aLabels, int aLeadsPerSide, bool aFourSides )
{
    const double left = 32, right = 68, top = 24, bottom = 76;

    aPen.rect( left, top, right, bottom, aPen.m_body );

    const double pitch = aFourSides ? 8.0 : 12.0;
    const double width = aFourSides ? 3.4 : 5.0;
    const double reach = 9.0;

    for( int i = 0; i < aLeadsPerSide; ++i )
    {
        const double y = 50 + ( i - ( aLeadsPerSide - 1 ) / 2.0 ) * pitch;

        aPen.rect( left - reach, y - width / 2, left, y + width / 2, aPen.m_lead );
        aPen.rect( right, y - width / 2, right + reach, y + width / 2, aPen.m_lead );

        if( aFourSides )
        {
            const double x = 50 + ( i - ( aLeadsPerSide - 1 ) / 2.0 ) * pitch;

            aPen.rect( x - width / 2, top - reach, x + width / 2, top, aPen.m_lead );
            aPen.rect( x - width / 2, bottom, x + width / 2, bottom + reach, aPen.m_lead );
        }
    }

    // Pin 1
    aPen.m_dc.SetBrush( wxBrush( aPen.m_text ) );
    aPen.m_dc.SetPen( *wxTRANSPARENT_PEN );
    const wxPoint pin1 = aPen.at( left + 4, top + 5 );
    aPen.m_dc.DrawCircle( pin1, std::max( 2, static_cast<int>( aPen.m_scale * 1.5 ) ) );

    if( !aLabels )
        return;

    // E: tip to tip across
    aPen.guide( left - reach, bottom + ( aFourSides ? reach : 0 ), left - reach, 92 );
    aPen.guide( right + reach, bottom + ( aFourSides ? reach : 0 ), right + reach, 92 );
    aPen.dimension( left - reach, 92, right + reach, 92, wxS( "E" ), 0, 0 );

    // E1: the body across
    aPen.guide( left, top, left, 8 );
    aPen.guide( right, top, right, 8 );
    aPen.dimension( left, 12, right, 12, wxS( "E1" ), 0, 0 );

    // D: the body down, and for four sides D1: tip to tip down
    const double bodyDimensionX = aFourSides ? 85 : 90;

    aPen.guide( right, top, bodyDimensionX + 3, top );
    aPen.guide( right, bottom, bodyDimensionX + 3, bottom );
    aPen.dimension( bodyDimensionX, top, bodyDimensionX, bottom, wxS( "D" ), aFourSides ? 0 : 5, aFourSides ? -12 : 0 );

    if( aFourSides )
    {
        aPen.guide( 50 + 1.7, top - reach, 97, top - reach );
        aPen.guide( 50 + 1.7, bottom + reach, 97, bottom + reach );
        aPen.dimension( 95, top - reach, 95, bottom + reach, wxS( "D1" ), 0, 12 );
    }

    // b: the width of the first left lead, e: the pitch from the second to the third, L: the length of the last
    const double leadY0 = 50 + ( 0 - ( aLeadsPerSide - 1 ) / 2.0 ) * pitch;
    const double leadY1 = leadY0 + pitch;
    const double leadY2 = leadY1 + pitch;
    const double leadYn = 50 + ( ( aLeadsPerSide - 1 ) / 2.0 ) * pitch;
    const double tipX = left - reach;

    aPen.guide( tipX - 6, leadY0 - width / 2, tipX, leadY0 - width / 2 );
    aPen.guide( tipX - 6, leadY0 + width / 2, tipX, leadY0 + width / 2 );
    aPen.dimension( tipX - 4, leadY0 - width / 2, tipX - 4, leadY0 + width / 2, wxS( "b" ), -5, 0 );

    aPen.guide( tipX - 12, leadY1, tipX, leadY1 );
    aPen.guide( tipX - 12, leadY2, tipX, leadY2 );
    aPen.dimension( tipX - 10, leadY1, tipX - 10, leadY2, wxS( "e" ), -5, 0 );

    aPen.guide( tipX, leadYn + width / 2, tipX, leadYn + width / 2 + 7 );
    aPen.guide( left, leadYn + width / 2, left, leadYn + width / 2 + 7 );
    aPen.dimension( tipX, leadYn + width / 2 + 5, left, leadYn + width / 2 + 5, wxS( "L" ), 0, 5 );
}


void drawNoLead( DIAGRAM_PEN& aPen, bool aLabels )
{
    const double left = 26, right = 74, top = 26, bottom = 74;

    aPen.rect( left, top, right, bottom, aPen.m_body );

    const int    count = 5;
    const double pitch = 7.0;
    const double width = 3.4;
    const double reach = 7.0;

    for( int i = 0; i < count; ++i )
    {
        const double y = 50 + ( i - ( count - 1 ) / 2.0 ) * pitch;
        const double x = y;

        aPen.rect( left, y - width / 2, left + reach, y + width / 2, aPen.m_pad );
        aPen.rect( right - reach, y - width / 2, right, y + width / 2, aPen.m_pad );
        aPen.rect( x - width / 2, top, x + width / 2, top + reach, aPen.m_pad );
        aPen.rect( x - width / 2, bottom - reach, x + width / 2, bottom, aPen.m_pad );
    }

    aPen.rect( 40, 40, 60, 60, aPen.m_lead );

    if( !aLabels )
        return;

    aPen.guide( left, bottom, left, 86 );
    aPen.guide( right, bottom, right, 86 );
    aPen.dimension( left, 82, right, 82, wxS( "D" ), 0, 0 );

    aPen.guide( right, top, 90, top );
    aPen.guide( right, bottom, 90, bottom );
    aPen.dimension( 86, top, 86, bottom, wxS( "E" ), 5, 0 );

    aPen.guide( 40, 60, 40, 70 );
    aPen.guide( 60, 60, 60, 70 );
    aPen.label( 50, 50, wxS( "D2 x E2" ) );

    const double leadY0 = 50 - 2 * pitch;
    const double leadY1 = leadY0 + pitch;
    const double leadY2 = leadY1 + pitch;
    const double leadYn = 50 + 2 * pitch;

    aPen.guide( left - 12, leadY0 - width / 2, left, leadY0 - width / 2 );
    aPen.guide( left - 12, leadY0 + width / 2, left, leadY0 + width / 2 );
    aPen.dimension( left - 8, leadY0 - width / 2, left - 8, leadY0 + width / 2, wxS( "b" ), -5, 0 );

    aPen.guide( left - 16, leadY1, left, leadY1 );
    aPen.guide( left - 16, leadY2, left, leadY2 );
    aPen.dimension( left - 14, leadY1, left - 14, leadY2, wxS( "e" ), -5, 0 );

    aPen.guide( left, leadYn + width / 2, left, leadYn + width / 2 + 7 );
    aPen.guide( left + reach, leadYn + width / 2, left + reach, leadYn + width / 2 + 7 );
    aPen.dimension( left, leadYn + width / 2 + 5, left + reach, leadYn + width / 2 + 5, wxS( "L" ), 0, 4 );
}

} // anonymous namespace


IPC_PACKAGE_DIAGRAM::IPC_PACKAGE_DIAGRAM( wxWindow* aParent, const wxSize& aSize ) :
        wxPanel( aParent, wxID_ANY, wxDefaultPosition, aSize, wxBORDER_SIMPLE )
{
    SetBackgroundStyle( wxBG_STYLE_PAINT );
    SetMinSize( aSize );
    Bind( wxEVT_PAINT, &IPC_PACKAGE_DIAGRAM::onPaint, this );
}


void IPC_PACKAGE_DIAGRAM::ShowFamily( PACKAGE_FAMILY aFamily, bool aLabels )
{
    m_showing = SHOWING::FAMILY;
    m_family = aFamily;
    m_labels = aLabels;
    Refresh();
}


void IPC_PACKAGE_DIAGRAM::ShowLandPattern( const LAND_PATTERN& aPattern )
{
    m_showing = SHOWING::LAND_PATTERN;
    m_pattern = aPattern;
    Refresh();
}


void IPC_PACKAGE_DIAGRAM::onPaint( wxPaintEvent& )
{
    wxAutoBufferedPaintDC dc( this );

    const wxColour background = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW );

    dc.SetBackground( wxBrush( background ) );
    dc.Clear();

    const wxSize size = GetClientSize();

    if( m_showing == SHOWING::FAMILY )
    {
        DIAGRAM_PEN pen( dc, size );

        switch( m_family )
        {
        case PACKAGE_FAMILY::CHIP: drawChip( pen, m_labels ); break;
        case PACKAGE_FAMILY::SOIC: drawGullWing( pen, m_labels, 4, false ); break;
        case PACKAGE_FAMILY::QFP: drawGullWing( pen, m_labels, 5, true ); break;
        case PACKAGE_FAMILY::QFN: drawNoLead( pen, m_labels ); break;
        }

        return;
    }

    // A land pattern, in millimeters, fitted into the panel with the courtyard's size as its bounds
    double minX, minY, maxX, maxY;
    LAND_PATTERN::Bounds( m_pattern.m_courtyard, minX, minY, maxX, maxY );

    if( minX > maxX )
        return;

    const double margin = 0.1 * std::max( maxX - minX, maxY - minY );
    const double scale = std::min( ( size.GetWidth() - 8 ) / ( maxX - minX + 2 * margin ),
                                   ( size.GetHeight() - 8 ) / ( maxY - minY + 2 * margin ) );
    const double centerX = ( minX + maxX ) / 2.0;
    const double centerY = ( minY + maxY ) / 2.0;

    auto map = [&]( double aX, double aY )
    {
        return wxPoint( static_cast<int>( std::lround( size.GetWidth() / 2.0 + ( aX - centerX ) * scale ) ),
                        static_cast<int>( std::lround( size.GetHeight() / 2.0 + ( aY - centerY ) * scale ) ) );
    };

    const wxColour text = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT );

    auto drawLines = [&]( const std::vector<LAND_LINE>& aLines, const wxPen& aPen )
    {
        dc.SetPen( aPen );

        for( const LAND_LINE& line : aLines )
            dc.DrawLine( map( line.m_start.m_x, line.m_start.m_y ), map( line.m_end.m_x, line.m_end.m_y ) );
    };

    drawLines( m_pattern.m_fabrication, wxPen( blend( text, background, 0.45 ), 1 ) );
    drawLines( m_pattern.m_courtyard, wxPen( text, 1, wxPENSTYLE_SHORT_DASH ) );

    dc.SetPen( *wxTRANSPARENT_PEN );

    for( const LAND_PAD& pad : m_pattern.m_pads )
    {
        const wxPoint a = map( pad.m_x - pad.m_width / 2, pad.m_y - pad.m_height / 2 );
        const wxPoint b = map( pad.m_x + pad.m_width / 2, pad.m_y + pad.m_height / 2 );

        if( pad.m_kind == LAND_PAD::KIND::PASTE )
        {
            dc.SetBrush( *wxTRANSPARENT_BRUSH );
            dc.SetPen( wxPen( blend( text, background, 0.45 ), 1 ) );
        }
        else
        {
            dc.SetBrush( wxBrush( blend( text, background, pad.m_kind == LAND_PAD::KIND::EXPOSED ? 0.35 : 0.7 ) ) );
            dc.SetPen( *wxTRANSPARENT_PEN );
        }

        dc.DrawRectangle( a.x, a.y, std::max( 1, b.x - a.x ), std::max( 1, b.y - a.y ) );
    }

    drawLines( m_pattern.m_silkscreen, wxPen( text, 2 ) );

    dc.SetBrush( wxBrush( text ) );
    dc.SetPen( *wxTRANSPARENT_PEN );

    for( const LAND_DOT& dot : m_pattern.m_silkscreenDots )
        dc.DrawCircle( map( dot.m_center.m_x, dot.m_center.m_y ),
                       std::max( 2, static_cast<int>( dot.m_radius * scale ) ) );
}

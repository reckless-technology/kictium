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


#include <widgets/processing_order_picture.h>

#include <cmath>
#include <utility>
#include <vector>

#include <wx/dcmemory.h>
#include <wx/settings.h>
#include <wx/window.h>


namespace
{
/// A color between the ink and the paper, for the helping lines
wxColour fadedInk( const wxColour& aInk, const wxColour& aPaper )
{
    return wxColour( ( aInk.Red() + aPaper.Red() * 3 ) / 4, ( aInk.Green() + aPaper.Green() * 3 ) / 4,
                     ( aInk.Blue() + aPaper.Blue() * 3 ) / 4 );
}


/// An arrow from the tail to the head with a filled head
void drawArrow( wxDC& aDc, wxPoint aTail, wxPoint aHead )
{
    const double headLength = 7.0;
    const double headHalfWidth = 3.5;
    double       dx = aHead.x - aTail.x;
    double       dy = aHead.y - aTail.y;
    double       length = std::hypot( dx, dy );
    double       ux = dx / length;
    double       uy = dy / length;
    wxPoint      base( aHead.x - wxRound( ux * headLength ), aHead.y - wxRound( uy * headLength ) );
    wxPoint head[3] = { aHead,
                        wxPoint( base.x - wxRound( uy * headHalfWidth ), base.y + wxRound( ux * headHalfWidth ) ),
                        wxPoint( base.x + wxRound( uy * headHalfWidth ), base.y - wxRound( ux * headHalfWidth ) ) };

    aDc.DrawLine( aTail, base );
    aDc.DrawPolygon( 3, head );
}
} // namespace


wxBitmap MakeProcessingOrderPicture( wxWindow* aWindow, bool aAreColumns, bool aIsVisitedTowardsHigh,
                                     bool aIsArrowTowardsHigh )
{
    wxBitmap   bitmap( PROCESSING_ORDER_PICTURE_SIZE, PROCESSING_ORDER_PICTURE_SIZE );
    wxMemoryDC dc( bitmap );
    wxColour   ink = wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT );
    wxColour   paper = aWindow->GetBackgroundColour();

    dc.SetBackground( wxBrush( paper ) );
    dc.Clear();

    const int low = 8;
    const int high = PROCESSING_ORDER_PICTURE_SIZE - 8;
    const int lines[3] = { 12, 24, 36 };

    std::vector<std::pair<wxPoint, wxPoint>> arrows; // tail and head, in the order visited

    for( int ii = 0; ii < 3; ++ii )
    {
        int line = lines[aIsVisitedTowardsHigh ? ii : 2 - ii];
        int tail = aIsArrowTowardsHigh ? low : high;
        int head = aIsArrowTowardsHigh ? high : low;

        if( aAreColumns )
            arrows.push_back( std::make_pair( wxPoint( line, tail ), wxPoint( line, head ) ) );
        else
            arrows.push_back( std::make_pair( wxPoint( tail, line ), wxPoint( head, line ) ) );
    }

    dc.SetPen( wxPen( fadedInk( ink, paper ), 1, wxPENSTYLE_SHORT_DASH ) );

    for( int ii = 0; ii < 2; ++ii )
        dc.DrawLine( arrows[ii].second, arrows[ii + 1].first );

    dc.SetPen( wxPen( ink, 2 ) );
    dc.SetBrush( wxBrush( ink ) );

    for( const auto& [tail, head] : arrows )
        drawArrow( dc, tail, head );

    dc.DrawCircle( arrows[0].first, 2 );

    dc.SelectObject( wxNullBitmap );
    return bitmap;
}

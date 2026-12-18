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
 */

#include <widgets/list_sort_indicator.h>

#include <kiplatform/reckless_palette.h>
#include <wx/bitmap.h>
#include <wx/imaglist.h>
#include <wx/listctrl.h>

#include <algorithm>
#include <cmath>


namespace
{
/// The triangle's size and the gap around it, in DIP: wide enough to read at the header's text height.
constexpr int ARROW_WIDTH_DIP = 9;
constexpr int ARROW_HEIGHT_DIP = 5;
constexpr int GAP_DIP = 5;

/// Each pixel's coverage is sampled on this many points a side.
constexpr int SAMPLES_PER_SIDE = 4;
} // namespace


LIST_SORT_INDICATOR::ARROW LIST_SORT_INDICATOR::ArrowFor( int aColumn, int aSortColumn, bool aIsAscending )
{
    if( aSortColumn < 0 || aColumn != aSortColumn )
        return ARROW::NONE;

    return aIsAscending ? ARROW::UP : ARROW::DOWN;
}


wxImage LIST_SORT_INDICATOR::MakeArrow( bool aIsUp, int aArrowWidth, int aArrowHeight, int aGap, unsigned aColor )
{
    const int width = aArrowWidth + 2 * aGap;
    wxImage   image( width, aArrowHeight );

    image.InitAlpha();

    const unsigned char red = ( aColor >> 16 ) & 0xff;
    const unsigned char green = ( aColor >> 8 ) & 0xff;
    const unsigned char blue = aColor & 0xff;

    for( int y = 0; y < aArrowHeight; ++y )
    {
        for( int x = 0; x < width; ++x )
        {
            image.SetRGB( x, y, red, green, blue );

            int covered = 0;

            for( int sampleY = 0; sampleY < SAMPLES_PER_SIDE; ++sampleY )
            {
                for( int sampleX = 0; sampleX < SAMPLES_PER_SIDE; ++sampleX )
                {
                    // The sample's place in the arrow, in pixels from its top left corner; the triangle's apex is the
                    // middle of the top edge for an up arrow, and of the bottom edge for a down one.
                    double pointX = x - aGap + ( sampleX + 0.5 ) / SAMPLES_PER_SIDE;
                    double pointY = y + ( sampleY + 0.5 ) / SAMPLES_PER_SIDE;

                    if( pointX < 0 || pointX > aArrowWidth )
                        continue;

                    double depth = aIsUp ? pointY : aArrowHeight - pointY;
                    double halfSpan = aArrowWidth / 2.0 * depth / aArrowHeight;

                    if( std::abs( pointX - aArrowWidth / 2.0 ) <= halfSpan )
                        ++covered;
                }
            }

            image.SetAlpha( x, y,
                            static_cast<unsigned char>( 255 * covered / ( SAMPLES_PER_SIDE * SAMPLES_PER_SIDE ) ) );
        }
    }

    return image;
}


bool LIST_SORT_INDICATOR::IsDrawnAsImage()
{
#ifdef __WXGTK__
    return true;
#else
    return false;
#endif
}


LIST_SORT_INDICATOR::LIST_SORT_INDICATOR( wxListCtrl* aList ) :
        m_list( aList ),
        m_upImage( -1 ),
        m_downImage( -1 )
{
    if( !IsDrawnAsImage() )
        return;

    const int arrowWidth = aList->FromDIP( ARROW_WIDTH_DIP );
    const int arrowHeight = aList->FromDIP( ARROW_HEIGHT_DIP );
    const int gap = aList->FromDIP( GAP_DIP );

    wxBitmap up( MakeArrow( true, arrowWidth, arrowHeight, gap, KIPLATFORM::RECKLESS_PALETTE::MUTED ) );
    wxBitmap down( MakeArrow( false, arrowWidth, arrowHeight, gap, KIPLATFORM::RECKLESS_PALETTE::MUTED ) );

    // An image list holds one size: the arrows go into the list's own if it has none yet, or join one whose images are
    // the arrows' size. Otherwise they are not shown and the system's indicator is the fallback.
    wxImageList* images = aList->GetImageList( wxIMAGE_LIST_SMALL );

    if( !images )
    {
        aList->AssignImageList( new wxImageList( up.GetWidth(), up.GetHeight(), true ), wxIMAGE_LIST_SMALL );
        images = aList->GetImageList( wxIMAGE_LIST_SMALL );
    }

    int imageWidth = up.GetWidth();
    int imageHeight = up.GetHeight();

    if( images->GetImageCount() > 0 )
        images->GetSize( 0, imageWidth, imageHeight );

    if( imageWidth == up.GetWidth() && imageHeight == up.GetHeight() )
    {
        m_upImage = images->Add( up );
        m_downImage = images->Add( down );
    }
}


void LIST_SORT_INDICATOR::Show( int aSortColumn, bool aIsAscending )
{
    if( m_upImage < 0 )
    {
        // Drawn by the system. ShowSortIndicator( -1 ) clears the arrow
        m_list->ShowSortIndicator( aSortColumn, aIsAscending );
        return;
    }

    for( int column = 0; column < m_list->GetColumnCount(); ++column )
    {
        int image = -1;

        switch( ArrowFor( column, aSortColumn, aIsAscending ) )
        {
        case ARROW::UP: image = m_upImage; break;
        case ARROW::DOWN: image = m_downImage; break;
        case ARROW::NONE: break;
        }

        wxListItem item;
        item.SetMask( wxLIST_MASK_IMAGE );
        item.SetImage( image );
        m_list->SetColumn( column, item );
    }
}

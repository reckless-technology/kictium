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
#include <widgets/row_choice_control.h>

#include <widgets/ui_common.h>

#include <algorithm>

#include <wx/dcbuffer.h>
#include <wx/menu.h>
#include <wx/renderer.h>
#include <wx/settings.h>

using KIGFX::COLOR4D;

namespace
{
/// The margin the colors are made with above each floor, so that a channel rounded to 8 bits stays above it
constexpr double ROUNDING_MARGIN = 1.03;

/// How far each step moves the chosen fill toward black or white
constexpr double FILL_STEP = 0.04;

/// The steps tried before the fill is left as far as it went: black and white are both reached well before
constexpr int FILL_STEPS = 200;

/// The menu ids of a drop-down's list, one per choice from this one
constexpr int FIRST_LIST_ID = wxID_HIGHEST + 1;


/// \a aPreferred when it reaches \a aFloor on \a aFill, else black or white, whichever stands further from it
COLOR4D readableOn( const COLOR4D& aFill, const COLOR4D& aPreferred, double aFloor )
{
    COLOR4D preferred( aPreferred.r, aPreferred.g, aPreferred.b, 1.0 );

    if( COLOR4D::ContrastRatio( preferred, aFill ) >= aFloor * ROUNDING_MARGIN )
        return preferred;

    if( COLOR4D::ContrastRatio( COLOR4D::BLACK, aFill ) >= COLOR4D::ContrastRatio( COLOR4D::WHITE, aFill ) )
        return COLOR4D::BLACK;

    return COLOR4D::WHITE;
}
} // namespace


ROW_CHOICE_COLORS RowChoiceColors( const COLOR4D& aBackground, const COLOR4D& aHighlight, const COLOR4D& aText )
{
    ROW_CHOICE_COLORS colors;
    colors.background = COLOR4D( aBackground.r, aBackground.g, aBackground.b, 1.0 );

    // Toward black on a background nearer white, toward white on one nearer black
    bool isBackgroundLight = COLOR4D::ContrastRatio( colors.background, COLOR4D::BLACK )
                             >= COLOR4D::ContrastRatio( colors.background, COLOR4D::WHITE );

    COLOR4D fill( aHighlight.r, aHighlight.g, aHighlight.b, 1.0 );

    for( int step = 0;
         step < FILL_STEPS
         && COLOR4D::ContrastRatio( fill, colors.background ) < ROW_CHOICE_COLORS::SHAPE_CONTRAST * ROUNDING_MARGIN;
         ++step )
    {
        fill = isBackgroundLight ? fill.Darkened( FILL_STEP ) : fill.Brightened( FILL_STEP );
    }

    colors.chosenFill = fill;
    colors.border = fill;
    colors.chosenText = readableOn( fill, aText, ROW_CHOICE_COLORS::TEXT_CONTRAST );
    colors.text = readableOn( colors.background, aText, ROW_CHOICE_COLORS::TEXT_CONTRAST );
    return colors;
}


int RowChoiceAfterKey( int aSelection, int aCount, int aKeyCode )
{
    if( aCount <= 0 )
        return aSelection;

    switch( aKeyCode )
    {
    case WXK_LEFT:
    case WXK_NUMPAD_LEFT: return std::max( 0, aSelection - 1 );

    case WXK_RIGHT:
    case WXK_NUMPAD_RIGHT: return std::min( aCount - 1, aSelection + 1 );

    case WXK_HOME:
    case WXK_NUMPAD_HOME: return 0;

    case WXK_END:
    case WXK_NUMPAD_END: return aCount - 1;

    case WXK_SPACE: return ( aSelection + 1 ) % aCount;

    default: return aSelection;
    }
}


bool RowChoiceShowsShortForms( const std::vector<int>& aNameWidths, const std::vector<int>& aSegmentWidths,
                               int aPadding )
{
    if( aSegmentWidths.size() < aNameWidths.size() )
        return true;

    for( size_t ii = 0; ii < aNameWidths.size(); ++ii )
    {
        if( aNameWidths[ii] + 2 * aPadding > aSegmentWidths[ii] )
            return true;
    }

    return false;
}


ROW_CHOICE_CONTROL::ROW_CHOICE_CONTROL( wxWindow* aParent, STYLE aStyle, const wxString& aName,
                                        const wxArrayString& aChoices ) :
        wxControl( aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxWANTS_CHARS ),
        m_style( aStyle ),
        m_rowName( aName ),
        m_choices( aChoices )
{
    SetBackgroundStyle( wxBG_STYLE_PAINT );
    SetName( KIUI::s_KeyedInputName ); // so the canvas leaves it the keys when the pointer goes back over it
    SetToolTip( aName );
    updateLabel();

    Bind( wxEVT_PAINT, &ROW_CHOICE_CONTROL::onPaint, this );
    Bind( wxEVT_LEFT_DOWN, &ROW_CHOICE_CONTROL::onLeftDown, this );
    Bind( wxEVT_LEFT_DCLICK, &ROW_CHOICE_CONTROL::onLeftDown, this );
    Bind( wxEVT_MOTION, &ROW_CHOICE_CONTROL::onMotion, this );
    Bind( wxEVT_KEY_DOWN, &ROW_CHOICE_CONTROL::onKeyDown, this );
    Bind( wxEVT_SET_FOCUS, &ROW_CHOICE_CONTROL::onFocus, this );
    Bind( wxEVT_KILL_FOCUS, &ROW_CHOICE_CONTROL::onFocus, this );
}


void ROW_CHOICE_CONTROL::SetSelection( int aIndex )
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_choices.size() ) || aIndex == m_selection )
        return;

    m_selection = aIndex;
    updateLabel();
    Refresh();
}


void ROW_CHOICE_CONTROL::SetShortChoices( const wxArrayString& aShortChoices )
{
    m_shortChoices = aShortChoices.size() == m_choices.size() ? aShortChoices : wxArrayString();
    Refresh();
}


bool ROW_CHOICE_CONTROL::IsShowingShortChoices() const
{
    if( m_style != STYLE::SEGMENTED || m_shortChoices.empty() )
        return false;

    std::vector<int> edges = segmentEdges();
    std::vector<int> nameWidths;
    std::vector<int> segmentWidths;

    for( size_t ii = 0; ii < m_choices.size(); ++ii )
    {
        nameWidths.push_back( GetTextExtent( m_choices[ii] ).x );

        if( ii + 1 < edges.size() )
            segmentWidths.push_back( edges[ii + 1] - edges[ii] );
    }

    return RowChoiceShowsShortForms( nameWidths, segmentWidths, segmentPadding() );
}


wxString ROW_CHOICE_CONTROL::ShownChoice( int aIndex ) const
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_choices.size() ) )
        return wxString();

    return IsShowingShortChoices() ? m_shortChoices[aIndex] : m_choices[aIndex];
}


int ROW_CHOICE_CONTROL::segmentPadding() const
{
    return FromDIP( 6 );
}


std::vector<int> ROW_CHOICE_CONTROL::segmentEdges() const
{
    int              count = std::max<int>( 1, static_cast<int>( m_choices.size() ) );
    int              width = GetClientSize().x;
    std::vector<int> edges;

    for( int ii = 0; ii <= count; ++ii )
        edges.push_back( width * ii / count );

    return edges;
}


int ROW_CHOICE_CONTROL::ChoiceAt( const wxPoint& aPoint ) const
{
    if( m_style != STYLE::SEGMENTED || aPoint.x < 0 || aPoint.y < 0 || aPoint.y >= GetClientSize().y )
        return -1;

    std::vector<int> edges = segmentEdges();

    for( size_t ii = 0; ii + 1 < edges.size() && ii < m_choices.size(); ++ii )
    {
        if( aPoint.x >= edges[ii] && aPoint.x < edges[ii + 1] )
            return static_cast<int>( ii );
    }

    return -1;
}


wxSize ROW_CHOICE_CONTROL::DoGetBestClientSize() const
{
    const int padding = FromDIP( 8 );
    int       widest = 0;
    int       height = 0;

    for( const wxString& choice : m_choices )
    {
        wxSize extent = GetTextExtent( choice );
        widest = std::max( widest, extent.x );
        height = std::max( height, extent.y );
    }

    int count = std::max<int>( 1, static_cast<int>( m_choices.size() ) );
    int width = m_style == STYLE::SEGMENTED ? count * ( widest + 2 * padding ) : widest + 3 * padding + height;

    return wxSize( width, height + FromDIP( 6 ) );
}


void ROW_CHOICE_CONTROL::onPaint( wxPaintEvent& aEvent [[maybe_unused]] )
{
    wxAutoBufferedPaintDC dc( this );
    const wxSize          size = GetClientSize();
    const int             padding = segmentPadding();

    ROW_CHOICE_COLORS colors = RowChoiceColors( COLOR4D( GetBackgroundColour() ),
                                                COLOR4D( wxSystemSettings::GetColour( wxSYS_COLOUR_HIGHLIGHT ) ),
                                                COLOR4D( GetForegroundColour() ) );

    if( !IsEnabled() )
        colors.text = colors.chosenText = COLOR4D( wxSystemSettings::GetColour( wxSYS_COLOUR_GRAYTEXT ) );

    dc.SetFont( GetFont() );
    dc.SetPen( *wxTRANSPARENT_PEN );
    dc.SetBrush( wxBrush( colors.background.ToColour() ) );
    dc.DrawRectangle( wxPoint( 0, 0 ), size );

    if( m_style == STYLE::SEGMENTED )
    {
        std::vector<int> edges = segmentEdges();
        bool             isShort = IsShowingShortChoices();

        for( size_t ii = 0; ii < m_choices.size() && ii + 1 < edges.size(); ++ii )
        {
            wxRect segment( edges[ii], 0, edges[ii + 1] - edges[ii], size.y );
            bool   isChosen = static_cast<int>( ii ) == m_selection;

            if( isChosen )
            {
                dc.SetBrush( wxBrush( colors.chosenFill.ToColour() ) );
                dc.DrawRectangle( segment );
            }

            wxString name = wxControl::Ellipsize( isShort ? m_shortChoices[ii] : m_choices[ii], dc, wxELLIPSIZE_END,
                                                  std::max( 0, segment.width - 2 * padding ) );
            dc.SetTextForeground( ( isChosen ? colors.chosenText : colors.text ).ToColour() );
            wxSize extent = dc.GetTextExtent( name );
            dc.DrawText( name, segment.x + ( segment.width - extent.x ) / 2, ( size.y - extent.y ) / 2 );

            if( isChosen && HasFocus() )
            {
                wxRendererNative::Get().DrawFocusRect( this, dc, segment.Deflate( FromDIP( 2 ) ) );
            }
        }

        dc.SetPen( wxPen( colors.border.ToColour(), 1 ) );

        for( size_t ii = 1; ii + 1 < edges.size(); ++ii )
            dc.DrawLine( edges[ii], 0, edges[ii], size.y );
    }
    else
    {
        const int arrowWidth = size.y / 2;
        wxString  choice = m_selection < static_cast<int>( m_choices.size() ) ? m_choices[m_selection] : wxString();
        wxString  name =
                wxControl::Ellipsize( choice, dc, wxELLIPSIZE_END, std::max( 0, size.x - 3 * padding - arrowWidth ) );

        dc.SetTextForeground( colors.text.ToColour() );
        dc.DrawText( name, padding, ( size.y - dc.GetTextExtent( name ).y ) / 2 );

        // The arrow, drawn in the text's color so it reads on any background
        const int center = size.x - padding - arrowWidth / 2;
        const int top = ( size.y - arrowWidth / 2 ) / 2;
        wxPoint   arrow[3] = { wxPoint( center - arrowWidth / 2, top ), wxPoint( center + arrowWidth / 2, top ),
                               wxPoint( center, top + arrowWidth / 2 ) };

        dc.SetPen( wxPen( colors.text.ToColour(), 1 ) );
        dc.SetBrush( wxBrush( colors.text.ToColour() ) );
        dc.DrawPolygon( 3, arrow );

        if( HasFocus() )
            wxRendererNative::Get().DrawFocusRect( this, dc, wxRect( size ).Deflate( FromDIP( 2 ) ) );

        dc.SetPen( wxPen( colors.border.ToColour(), 1 ) );
    }

    dc.SetBrush( *wxTRANSPARENT_BRUSH );
    dc.DrawRectangle( wxPoint( 0, 0 ), size );
}


void ROW_CHOICE_CONTROL::onLeftDown( wxMouseEvent& aEvent )
{
    SetFocus();

    if( m_style == STYLE::SEGMENTED )
    {
        if( int index = ChoiceAt( aEvent.GetPosition() ); index >= 0 )
            choose( index );
    }
    else
    {
        openList();
    }
}


void ROW_CHOICE_CONTROL::onMotion( wxMouseEvent& aEvent )
{
    int index = ChoiceAt( aEvent.GetPosition() );

    if( index != m_toolTipChoice )
    {
        m_toolTipChoice = index;
        SetToolTip( index >= 0 ? m_rowName + wxS( ": " ) + m_choices[index] : m_rowName );
    }

    aEvent.Skip();
}


void ROW_CHOICE_CONTROL::onKeyDown( wxKeyEvent& aEvent )
{
    const int keyCode = aEvent.GetKeyCode();

    if( keyCode == WXK_TAB )
    {
        Navigate( aEvent.ShiftDown() ? wxNavigationKeyEvent::IsBackward : wxNavigationKeyEvent::IsForward );
        return;
    }

    if( m_style == STYLE::DROP_DOWN
        && ( keyCode == WXK_RETURN || keyCode == WXK_NUMPAD_ENTER || keyCode == WXK_F4 || keyCode == WXK_SPACE
             || ( aEvent.AltDown() && ( keyCode == WXK_DOWN || keyCode == WXK_NUMPAD_DOWN ) ) ) )
    {
        openList();
        return;
    }

    if( !aEvent.HasAnyModifiers()
        && ( keyCode == WXK_UP || keyCode == WXK_DOWN || keyCode == WXK_NUMPAD_UP || keyCode == WXK_NUMPAD_DOWN ) )
    {
        if( m_leave )
            m_leave( keyCode == WXK_DOWN || keyCode == WXK_NUMPAD_DOWN );

        return;
    }

    int next = RowChoiceAfterKey( m_selection, static_cast<int>( m_choices.size() ), keyCode );

    if( next == m_selection && !aEvent.HasAnyModifiers()
        && ( keyCode == WXK_LEFT || keyCode == WXK_RIGHT || keyCode == WXK_HOME || keyCode == WXK_END
             || keyCode == WXK_SPACE ) )
    {
        return; // at the end already: the key is still the control's, not the grid's
    }

    if( next == m_selection )
    {
        aEvent.Skip();
        return;
    }

    choose( next );
}


void ROW_CHOICE_CONTROL::onFocus( wxFocusEvent& aEvent )
{
    Refresh();
    aEvent.Skip();
}


void ROW_CHOICE_CONTROL::choose( int aIndex )
{
    if( aIndex < 0 || aIndex >= static_cast<int>( m_choices.size() ) || aIndex == m_selection )
        return;

    m_selection = aIndex;
    updateLabel();
    Refresh();

    wxCommandEvent changed( wxEVT_CHOICE, GetId() );
    changed.SetEventObject( this );
    changed.SetInt( aIndex );
    changed.SetString( m_choices[aIndex] );
    ProcessWindowEvent( changed );
}


void ROW_CHOICE_CONTROL::openList()
{
    wxMenu list;

    for( size_t ii = 0; ii < m_choices.size(); ++ii )
    {
        wxMenuItem* item = list.AppendRadioItem( FIRST_LIST_ID + static_cast<int>( ii ), m_choices[ii] );
        item->Check( static_cast<int>( ii ) == m_selection );
    }

    int chosen = -1;

    list.Bind( wxEVT_MENU,
               [&chosen]( wxCommandEvent& aEvent )
               {
                   chosen = aEvent.GetId() - FIRST_LIST_ID;
               } );

    PopupMenu( &list, 0, GetClientSize().y );

    if( chosen >= 0 )
        choose( chosen );
}


void ROW_CHOICE_CONTROL::updateLabel()
{
    wxString choice = m_selection < static_cast<int>( m_choices.size() ) ? m_choices[m_selection] : wxString();
    SetLabel( m_rowName + wxS( ": " ) + choice );
}

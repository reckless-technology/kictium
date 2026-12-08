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

#include "sch_in_place_editor.h"

#include <algorithm>
#include <cmath>

#include <class_draw_panel_gal.h>
#include <view/view.h>
#include <wx/font.h>
#include <wx/frame.h>
#include <wx/settings.h>
#include <wx/textctrl.h>


namespace
{

/// The room around the text inside the box, in pixels
constexpr int BOX_PADDING = 3;

/// The narrowest the box is, in pixels
constexpr int MIN_BOX_WIDTH = 96;

/// How far apart the luminances of the text and its background must be to be read, of a range from 0 to 1
constexpr double MIN_LUMINANCE_DIFFERENCE = 0.45;

double linearChannel( unsigned char aChannel )
{
    const double value = aChannel / 255.0;

    return value <= 0.04045 ? value / 12.92 : std::pow( ( value + 0.055 ) / 1.055, 2.4 );
}

} // namespace


double SCH_IN_PLACE_EDITOR::Luminance( const wxColour& aColor )
{
    return 0.2126 * linearChannel( aColor.Red() ) + 0.7152 * linearChannel( aColor.Green() )
           + 0.0722 * linearChannel( aColor.Blue() );
}


int SCH_IN_PLACE_EDITOR::FontPixelHeight( int aTextHeight )
{
    return std::clamp( aTextHeight, MIN_FONT_PIXELS, MAX_FONT_PIXELS );
}


wxRect SCH_IN_PLACE_EDITOR::BoxRectangle( const wxRect& aItemRectangle, bool aIsVertical, int aTextWidth,
                                          int aFontHeight, const wxSize& aCanvasSize )
{
    const int width = std::max(
            { aTextWidth + 2 * BOX_PADDING, aIsVertical ? 0 : aItemRectangle.width + 2 * BOX_PADDING, MIN_BOX_WIDTH } );
    const int height = aFontHeight;

    int x = aIsVertical ? aItemRectangle.x + aItemRectangle.width / 2 - width / 2 : aItemRectangle.x - BOX_PADDING;
    int y = aItemRectangle.y + aItemRectangle.height / 2 - height / 2;

    // Lie inside the canvas, and shrink to it where it is narrower than the box
    wxRect box( x, y, std::min( width, aCanvasSize.x ), std::min( height, aCanvasSize.y ) );

    box.x = std::clamp( box.x, 0, std::max( 0, aCanvasSize.x - box.width ) );
    box.y = std::clamp( box.y, 0, std::max( 0, aCanvasSize.y - box.height ) );

    return box;
}


void SCH_IN_PLACE_EDITOR::TextEntryColors( const wxColour& aSystemBackground, const wxColour& aSystemText,
                                           wxColour& aBackground, wxColour& aForeground )
{
    const double backgroundLuminance = Luminance( aSystemBackground );

    if( std::abs( backgroundLuminance - Luminance( aSystemText ) ) >= MIN_LUMINANCE_DIFFERENCE )
    {
        aBackground = aSystemBackground;
        aForeground = aSystemText;
        return;
    }

    const bool isLight = backgroundLuminance >= 0.5;

    aBackground = isLight ? wxColour( 255, 255, 255 ) : wxColour( 0, 0, 0 );
    aForeground = isLight ? wxColour( 0, 0, 0 ) : wxColour( 255, 255, 255 );
}


SCH_IN_PLACE_EDITOR::SCH_IN_PLACE_EDITOR( EDA_DRAW_PANEL_GAL* aCanvas, const wxRect& aItemRectangle, bool aIsVertical,
                                          int aTextHeight, const wxString& aInitialText, COMMIT_FUNCTION aOnCommit,
                                          CLOSED_FUNCTION aOnClosed ) :
        m_canvas( aCanvas ),
        m_canvasRef( aCanvas ),
        m_onCommit( std::move( aOnCommit ) ),
        m_onClosed( std::move( aOnClosed ) ),
        m_openedAtScale( 0.0 ),
        m_isFinishing( false ),
        m_isViewCheckPending( false ),
        m_isCanvasBound( false )
{
    // The box is a borderless window of its own over the canvas, not a child of it: the canvas draws with OpenGL
    // in a native surface of its own, which a child control is not drawn over
    wxFrame* window = new wxFrame( wxGetTopLevelParent( m_canvas ), wxID_ANY, wxEmptyString, wxDefaultPosition,
                                   wxDefaultSize, wxFRAME_NO_TASKBAR | wxFRAME_FLOAT_ON_PARENT | wxBORDER_NONE );

    m_window = window;

    wxTextCtrl* ctrl = new wxTextCtrl( window, wxID_ANY, aInitialText, wxDefaultPosition, wxDefaultSize,
                                       wxTE_PROCESS_ENTER | wxTE_PROCESS_TAB | wxBORDER_NONE );

    m_ctrl = ctrl;

    wxFont font = wxSystemSettings::GetFont( wxSYS_DEFAULT_GUI_FONT );
    font.SetPixelSize( wxSize( 0, FontPixelHeight( aTextHeight ) ) );
    m_ctrl->SetFont( font );

    wxColour background;
    wxColour foreground;

    TextEntryColors( wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOW ),
                     wxSystemSettings::GetColour( wxSYS_COLOUR_WINDOWTEXT ), background, foreground );
    window->SetBackgroundColour( background );
    m_ctrl->SetBackgroundColour( background );
    m_ctrl->SetForegroundColour( foreground );

    // Room to type a few more characters than the text has
    const int    textWidth = m_ctrl->GetTextExtent( aInitialText ).x + 4 * m_ctrl->GetCharWidth();
    const wxRect box =
            BoxRectangle( aItemRectangle, aIsVertical, textWidth, m_ctrl->GetBestSize().y, m_canvas->GetClientSize() );

    // The box is in the canvas's window coordinates; the window is on the screen
    window->SetSize( wxRect( m_canvas->ClientToScreen( box.GetPosition() ), box.GetSize() ) );
    m_ctrl->SetSize( wxRect( wxPoint( 0, 0 ), box.GetSize() ) );

    KIGFX::VIEW* view = m_canvas->GetView();

    m_openedAtCenter = view->GetCenter();
    m_openedAtScale = view->GetScale();

    m_ctrl->Bind( wxEVT_KEY_DOWN, &SCH_IN_PLACE_EDITOR::onKeyDown, this );
    m_ctrl->Bind( wxEVT_KILL_FOCUS, &SCH_IN_PLACE_EDITOR::onKillFocus, this );
    m_canvas->Bind( wxEVT_LEFT_DOWN, &SCH_IN_PLACE_EDITOR::onCanvasMouseDown, this );
    m_canvas->Bind( wxEVT_RIGHT_DOWN, &SCH_IN_PLACE_EDITOR::onCanvasMouseDown, this );
    m_canvas->Bind( wxEVT_PAINT, &SCH_IN_PLACE_EDITOR::onCanvasPaint, this );
    m_isCanvasBound = true;

    window->Show();
    m_ctrl->SetFocus();
    m_ctrl->SetInsertionPoint( 0 );
}


SCH_IN_PLACE_EDITOR::~SCH_IN_PLACE_EDITOR()
{
    // The canvas and the box go with the frame, and may be gone before the tool that owns this
    if( !m_canvasRef )
        return;

    unbindCanvas();

    // Ended without a word, as when the editor closes with the tool: not a commit, and no one to tell
    if( m_window )
    {
        m_window->Hide();
        m_canvas->SetFocus();
        m_window->Destroy();
    }
}


void SCH_IN_PLACE_EDITOR::unbindCanvas()
{
    if( !m_isCanvasBound )
        return;

    m_canvas->Unbind( wxEVT_LEFT_DOWN, &SCH_IN_PLACE_EDITOR::onCanvasMouseDown, this );
    m_canvas->Unbind( wxEVT_RIGHT_DOWN, &SCH_IN_PLACE_EDITOR::onCanvasMouseDown, this );
    m_canvas->Unbind( wxEVT_PAINT, &SCH_IN_PLACE_EDITOR::onCanvasPaint, this );
    m_isCanvasBound = false;
}


void SCH_IN_PLACE_EDITOR::Finish( bool aIsCommitted )
{
    if( !m_ctrl || m_isFinishing )
        return;

    m_isFinishing = true;

    if( aIsCommitted && m_onCommit && !m_onCommit( m_ctrl->GetValue() ) )
    {
        // Refused, as a dialog stays open on text it will not take: the user corrects it
        m_isFinishing = false;
        m_isViewCheckPending = false;
        m_ctrl->SetFocus();
        return;
    }

    unbindCanvas();

    wxFrame* window = m_window;

    m_ctrl.Release();
    m_window.Release();

    // The focus goes back before the box goes, so that nothing ever holds it while it is destroyed
    window->Hide();
    m_canvas->SetFocus();
    window->Destroy();

    if( m_onClosed )
        m_onClosed( !aIsCommitted );
}


void SCH_IN_PLACE_EDITOR::onKeyDown( wxKeyEvent& aEvent )
{
    switch( aEvent.GetKeyCode() )
    {
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
        // Deferred, so that a message the owner shows is not shown from inside a key event
        CallAfter(
                [this]()
                {
                    Finish( true );
                } );
        return;

    case WXK_ESCAPE:
        CallAfter(
                [this]()
                {
                    Finish( false );
                } );
        return;

    case WXK_TAB:
        // Does nothing, and the box stays open: not skipped, so the control does not type it either
        return;

    default: aEvent.Skip();
    }
}


void SCH_IN_PLACE_EDITOR::onKillFocus( wxFocusEvent& aEvent )
{
    aEvent.Skip();

    if( m_ctrl && !m_isFinishing )
        CallAfter(
                [this]()
                {
                    Finish( true );
                } );
}


void SCH_IN_PLACE_EDITOR::onCanvasMouseDown( wxMouseEvent& aEvent )
{
    aEvent.Skip();

    if( m_ctrl && !m_isFinishing )
        CallAfter(
                [this]()
                {
                    Finish( true );
                } );
}


void SCH_IN_PLACE_EDITOR::onCanvasPaint( wxPaintEvent& aEvent )
{
    aEvent.Skip();

    if( !m_ctrl || m_isFinishing || m_isViewCheckPending )
        return;

    KIGFX::VIEW* view = m_canvas->GetView();

    if( view->GetCenter() != m_openedAtCenter || view->GetScale() != m_openedAtScale )
    {
        m_isViewCheckPending = true;
        CallAfter(
                [this]()
                {
                    Finish( true );
                } );
    }
}

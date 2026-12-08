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

#ifndef SCH_IN_PLACE_EDITOR_H
#define SCH_IN_PLACE_EDITOR_H

#include <functional>

#include <math/vector2d.h>
#include <wx/colour.h>
#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/frame.h>
#include <wx/string.h>
#include <wx/weakref.h>

class EDA_DRAW_PANEL_GAL;
class wxFrame;
class wxTextCtrl;


/**
 * A borderless single-line text box over the schematic canvas, where the text of an item is edited where it is
 * drawn. It knows nothing of the item: it is given the text and the place, and tells its owner what the user did
 * through three functions. The owner decides what a commit means and that is SCH_IN_PLACE_TEXT's.
 *
 * Keys: `Enter` commits, `Esc` abandons and `Tab` does nothing. A click on the canvas outside the box, and the box
 * losing the focus, commit. The box is a child of the canvas, drawn at a place in the canvas's window coordinates, so
 * it does not follow the view: **any change of the view's center or scale closes it, committing, as the keys do**.
 * The focus goes back to the canvas whichever way it ends.
 */
class SCH_IN_PLACE_EDITOR : public wxEvtHandler
{
public:
    /// What the owner does with the text the user finished with. Returns false to refuse it, the box staying open.
    using COMMIT_FUNCTION = std::function<bool( const wxString& aText )>;

    /// Told once, when the box has ended and gone, whichever way.
    using CLOSED_FUNCTION = std::function<void( bool aIsAbandoned )>;

    /**
     * @param aCanvas is the canvas the box covers.
     * @param aItemRectangle is where the item's text is on the canvas, in the canvas's window coordinates.
     * @param aIsVertical is true when the text runs up the canvas, whose box is horizontal all the same.
     * @param aTextHeight is the height of the text on the canvas, in pixels.
     * @param aInitialText is the text to start with, with the caret before it.
     */
    SCH_IN_PLACE_EDITOR( EDA_DRAW_PANEL_GAL* aCanvas, const wxRect& aItemRectangle, bool aIsVertical, int aTextHeight,
                         const wxString& aInitialText, COMMIT_FUNCTION aOnCommit, CLOSED_FUNCTION aOnClosed );

    ~SCH_IN_PLACE_EDITOR() override;

    /// Whether the box is still on the canvas.
    bool IsOpen() const { return m_ctrl.get() != nullptr; }

    /// Commit what has been typed, or abandon it, and close. Does nothing once closed. A commit that is refused
    /// leaves the box open.
    void Finish( bool aIsCommitted );

    /// The smallest and the largest font height of the box in pixels, whatever the text's own height on the canvas.
    static constexpr int MIN_FONT_PIXELS = 16;
    static constexpr int MAX_FONT_PIXELS = 40;

    /// The font height in pixels for text drawn \a aTextHeight pixels high, held between the two limits above.
    static int FontPixelHeight( int aTextHeight );

    /**
     * Where the box goes, in the canvas's window coordinates, for text whose extent is \a aItemRectangle on the
     * canvas and whose typed width is at least \a aTextWidth. The box covers the item's text with some room to type,
     * is never narrower than a few characters or taller than a line of its font (\a aFontHeight), starts at the
     * item's left edge for horizontal text and is centered on the item for vertical text, and is moved to lie inside
     * the canvas of size \a aCanvasSize.
     */
    static wxRect BoxRectangle( const wxRect& aItemRectangle, bool aIsVertical, int aTextWidth, int aFontHeight,
                                const wxSize& aCanvasSize );

    /**
     * The colors of the box, from the system's text-entry colors \a aSystemBackground and \a aSystemText. They are
     * used when their luminance differs enough to read, and otherwise replaced by black on white or white on black,
     * whichever the system background is nearer to, so that the text never vanishes in a theme that gets it wrong.
     */
    static void TextEntryColors( const wxColour& aSystemBackground, const wxColour& aSystemText, wxColour& aBackground,
                                 wxColour& aForeground );

    /// The relative luminance of a color, 0 for black and 1 for white.
    static double Luminance( const wxColour& aColor );

private:
    void onKeyDown( wxKeyEvent& aEvent );
    void onKillFocus( wxFocusEvent& aEvent );
    void onCanvasMouseDown( wxMouseEvent& aEvent );
    void onCanvasPaint( wxPaintEvent& aEvent );
    void unbindCanvas();

    EDA_DRAW_PANEL_GAL*   m_canvas;
    wxWeakRef<wxWindow>   m_canvasRef; ///< Goes null when the canvas is destroyed first, as with its frame
    wxWeakRef<wxFrame>    m_window;    ///< The borderless window that holds the box
    wxWeakRef<wxTextCtrl> m_ctrl;
    COMMIT_FUNCTION       m_onCommit;
    CLOSED_FUNCTION       m_onClosed;
    VECTOR2D              m_openedAtCenter;
    double                m_openedAtScale;
    bool                  m_isFinishing; ///< Finish() is running, so the focus and mouse events it causes are its own
    bool                  m_isViewCheckPending;
    bool                  m_isCanvasBound;
};

#endif // SCH_IN_PLACE_EDITOR_H

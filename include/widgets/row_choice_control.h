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
#ifndef ROW_CHOICE_CONTROL_H
#define ROW_CHOICE_CONTROL_H

#include <functional>
#include <vector>

#include <wx/arrstr.h>
#include <wx/control.h>
#include <wx/string.h>

#include <gal/color4d.h>

class wxFocusEvent;
class wxKeyEvent;
class wxMouseEvent;
class wxPaintEvent;

/**
 * The colors of a row choice, made from the look's: the window background, the highlight color (the house accent,
 * which a checked toolbar button is drawn in too) and the text color. The chosen segment is filled with the highlight,
 * moved darker on a light background or lighter on a dark one until it stands at least
 * ROW_CHOICE_COLORS::SHAPE_CONTRAST from the background, so it reads by luminance, not hue; the border is the same
 * color. Each text color is the given one, or black or white, whichever reaches ROW_CHOICE_COLORS::TEXT_CONTRAST on
 * the fill under it.
 */
struct ROW_CHOICE_COLORS
{
    static constexpr double SHAPE_CONTRAST = 3.0; ///< the floor for a drawn shape against what it sits on
    static constexpr double TEXT_CONTRAST = 4.5;  ///< the floor for text against its fill

    KIGFX::COLOR4D background; ///< an unchosen segment, and a drop-down's face
    KIGFX::COLOR4D border;     ///< the outline and the lines between segments
    KIGFX::COLOR4D chosenFill; ///< the chosen segment
    KIGFX::COLOR4D chosenText; ///< the chosen segment's name
    KIGFX::COLOR4D text;       ///< an unchosen segment's name, and a drop-down's
};

ROW_CHOICE_COLORS RowChoiceColors( const KIGFX::COLOR4D& aBackground, const KIGFX::COLOR4D& aHighlight,
                                   const KIGFX::COLOR4D& aText );

/**
 * The choice a key moves to in a row of \a aCount choices from \a aSelection: Left the one before, Right the one after
 * (neither wraps), Home the first, End the last, and Space the one after, round to the first. Up and Down are not
 * here: they leave the row, as they do every row of the grid.
 * @return \a aSelection for any other key
 */
int RowChoiceAfterKey( int aSelection, int aCount, int aKeyCode );

/**
 * Whether a segmented row shows its short forms: when any choice's full name, \a aNameWidths, with \a aPadding on each
 * side, is wider than its own segment, \a aSegmentWidths (in the same order). All the segments or none, so the row
 * reads as one; a row with fewer widths than names counts as not fitting.
 */
bool RowChoiceShowsShortForms( const std::vector<int>& aNameWidths, const std::vector<int>& aSegmentWidths,
                               int aPadding );

/**
 * A choice that takes a whole row of the Properties panel, as Altium's do while a placement is paused (#760): either
 * a segmented control, one button per choice with the chosen one pressed, or a drop-down as wide as the row, whose
 * choice shows whole. A click, Left, Right, Home, End and Space change the choice; a drop-down opens its list on a
 * click, Enter, Space, F4 or Alt+Down; Up and Down leave the row, through the handler SetLeaveHandler() gives. A change
 * sends wxEVT_CHOICE with the new index as its int and the choice as its string. Its label names the row and the
 * choice ("Fill Style: Solid"), which is what a screen reader announces. A segmented row given short forms
 * (SetShortChoices()) shows them in every segment once a full name no longer fits its own (RowChoiceShowsShortForms());
 * the tooltip over a segment names its choice in full.
 */
class ROW_CHOICE_CONTROL : public wxControl
{
public:
    enum class STYLE
    {
        SEGMENTED, ///< one button per choice
        DROP_DOWN  ///< the choice shown whole, with a list
    };

    ROW_CHOICE_CONTROL( wxWindow* aParent, STYLE aStyle, const wxString& aName, const wxArrayString& aChoices );

    STYLE GetStyle() const { return m_style; }

    const wxArrayString& GetChoices() const { return m_choices; }

    int GetSelection() const { return m_selection; }

    /// Show \a aIndex as chosen, sending no event.
    void SetSelection( int aIndex );

    /// The short form of each choice, in the same order; empty, or of another count, for none.
    void SetShortChoices( const wxArrayString& aShortChoices );

    /// Whether the segments show the short forms at the control's present width and font.
    bool IsShowingShortChoices() const;

    /// The name segment \a aIndex shows before any cutting short: its short form or its full name.
    wxString ShownChoice( int aIndex ) const;

    /// The choice under \a aPoint, in the control's own coordinates, or -1; for a drop-down, -1 always.
    int ChoiceAt( const wxPoint& aPoint ) const;

    bool AcceptsFocusFromKeyboard() const override { return IsEnabled(); }

    /// What Up (false) and Down (true) do: move to the row above or below the control's.
    void SetLeaveHandler( std::function<void( bool aIsDown )> aLeave ) { m_leave = std::move( aLeave ); }

protected:
    wxSize DoGetBestClientSize() const override;

private:
    void onPaint( wxPaintEvent& aEvent );
    void onLeftDown( wxMouseEvent& aEvent );
    void onMotion( wxMouseEvent& aEvent );
    void onKeyDown( wxKeyEvent& aEvent );
    void onFocus( wxFocusEvent& aEvent );

    /// Make \a aIndex the choice and send wxEVT_CHOICE, if it is a change.
    void choose( int aIndex );

    void openList();

    void updateLabel();

    /// The left edge of each segment, and the right edge of the last.
    std::vector<int> segmentEdges() const;

    /// The space between a segment's edge and its name
    int segmentPadding() const;

    STYLE         m_style;
    wxString      m_rowName;
    wxArrayString m_choices;
    wxArrayString m_shortChoices;
    int           m_selection = 0;
    int           m_toolTipChoice = -1; ///< The segment the tooltip names, or -1 for the row's name

    std::function<void( bool aIsDown )> m_leave;
};

#endif // ROW_CHOICE_CONTROL_H

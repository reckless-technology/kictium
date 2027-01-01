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

#ifndef PCB_LAYER_TAB_BAR_H
#define PCB_LAYER_TAB_BAR_H

#include <vector>

#include <wx/panel.h>
#include <wx/string.h>

#include <layer_ids.h>

class PCB_BASE_EDIT_FRAME;
class wxMenu;


/**
 * The layer tab bar docked under the canvas of the PCB and footprint editors (Altium-style note, #pcb-views).
 *
 * A swatch in the active layer's color opens the layer presets. After it come one tab per visible layer in stack order,
 * each a color box and the layer's name; the active tab is drawn on a lighter background and underlined, and its name
 * is bold, so it stands out by luminance and shape and not by hue. The Layer Tabs options leave the boxes off a group
 * of layers, and the bold off the name. A click makes a layer active, and a right click offers
 * hiding the layer, showing all layers, showing only the copper layers and the presets. The bar scrolls when its tabs
 * do not fit.
 *
 * The bar holds no state of its own beyond how far it is scrolled. Every repaint reads the board's visible layers, the
 * color theme and the frame's active layer afresh, and the Appearance panel tells the bar when any of them changes.
 */
class PCB_LAYER_TAB_BAR : public wxPanel
{
public:
    explicit PCB_LAYER_TAB_BAR( PCB_BASE_EDIT_FRAME* aFrame );

    /// The visible layers, a color, the active layer, the layer names or the board changed: repaint and keep the
    /// active tab in view.
    void OnLayerStateChanged();

protected:
    wxSize DoGetBestSize() const override;

private:
    /// Where one tab sits when the bar is scrolled to the start
    struct TAB_SLOT
    {
        PCB_LAYER_ID layer;
        wxString     name;
        bool         hasColorBox;
        wxRect       rect;
    };

    /// The whole bar for the current state of the board, laid out for the window's present width
    struct LAYOUT
    {
        wxRect                swatch;
        wxRect                leftArrow;
        wxRect                rightArrow;
        wxRect                tabArea; ///< the part of the bar the tabs scroll in
        std::vector<TAB_SLOT> tabs;    ///< positions with no scroll offset applied
        int                   contentWidth = 0;
        bool                  isOverflowing = false;
    };

    LAYOUT computeLayout() const;

    /// Whether the Layer Tabs options give this layer's tab its color box
    bool hasColorBox( PCB_LAYER_ID aLayer ) const;

    bool isCurrentNameBold() const;

    int  maxScrollOffset( const LAYOUT& aLayout ) const;
    void scrollBy( int aPixels );
    void scrollActiveTabIntoView();

    void onPaint( wxPaintEvent& aEvent );
    void onSize( wxSizeEvent& aEvent );
    void onLeftDown( wxMouseEvent& aEvent );
    void onRightDown( wxMouseEvent& aEvent );
    void onMouseWheel( wxMouseEvent& aEvent );
    void onMenuCommand( wxCommandEvent& aEvent );

    void showPresetsMenu();
    void showContextMenu( PCB_LAYER_ID aLayer );
    void appendPresets( wxMenu* aMenu );

    PCB_BASE_EDIT_FRAME* m_frame;

    /// How far the tabs are scrolled, in pixels: the one thing the bar keeps
    int m_scrollOffset;

    /// Only for the length of one popup menu
    PCB_LAYER_ID          m_menuLayer;
    std::vector<wxString> m_menuPresetNames;
};

#endif // PCB_LAYER_TAB_BAR_H

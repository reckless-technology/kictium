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

#ifndef KEY_ROUTER_H
#define KEY_ROUTER_H

#include <functional>
#include <vector>

#include <wx/string.h>

class wxKeyEvent;
class wxWindow;


/**
 * A key press as the router reads it: wxWidgets' key code, and the modifiers held.
 */
struct KEY_PRESS
{
    int  keyCode = 0;
    bool isShiftDown = false;
    bool isCtrlDown = false; ///< the shortcut modifier: Ctrl, or Command on macOS
    bool isAltDown = false;
    bool isMetaDown = false;

    /// The physical Control key where it is a key of its own (macOS). Never set elsewhere, where it is isCtrlDown.
    bool isPhysicalCtrlDown = false;

    static KEY_PRESS FromEvent( const wxKeyEvent& aEvent );
};


/// Which keys the focused control keeps for itself.
enum class CONTROL_KEEPS
{
    NO_KEYS,           ///< a button, a check box, a tab strip, the frame, or no control
    TYPED_TEXT,        ///< every key: a text box, a search box, a code editor, a spin box
    TEXT_TO_READ,      ///< every key but the function keys: a read-only text box
    NAVIGATION,        ///< every key but the function keys: a choice, a slider, a list box, the library tree
    LIST_KEYS,         ///< a list control, a tree, a grid: as NAVIGATION, but see FRAME_FACTS::doListsPassLetters
    PROPERTY_GRID_KEYS ///< a property grid with no editor open (KIUI::DoesPropertyGridKeepKey)
};


/// Where the keyboard focus is.
struct FOCUS_FACTS
{
    bool          isOnShownCanvas = false;     ///< on the canvas of the view that is shown, which has its own key path
    wxString      panel;                       ///< the panel pane that contains the focus; empty with none
    bool          isInAppearancePanel = false; ///< that pane is the Appearance panel
    CONTROL_KEEPS controlKeeps = CONTROL_KEEPS::NO_KEYS;
};


/// The key that closes a document tab, which differs between the editors.
enum class CLOSE_TAB_KEY
{
    NO_KEY, ///< no tab to close
    CTRL_F4,
    CTRL_W
};


/// What the frame has, and what it shows.
struct FRAME_FACTS
{
    bool          hasDocumentTabs = false; ///< document, sheet, footprint or symbol tabs
    CLOSE_TAB_KEY closeTabKey = CLOSE_TAB_KEY::NO_KEY;

    bool canSwitchLayerPresets = false; ///< the layer-preset switcher has something to show, or is opening
    bool canSwitchViewports = false;    ///< the viewport switcher has something to show, or is opening

    /// The Ctrl of Ctrl+Tab and Ctrl+` is the physical Control key, which only macOS tells from the shortcut modifier.
    bool isTabModifierPhysicalCtrl = false;

    /// Alt+Tab opens the viewport switcher (macOS), not Shift+Tab.
    bool isViewportModifierAlt = false;

    int  panelFocusHotKey = 0;         ///< the hotkey of ACTIONS::switchPanelFocus, 0 when it has none
    bool hasShownViewTools = false;    ///< the view that is shown (the canvas or the 3D view) has tools
    bool isDrawingCanvasShown = false; ///< the canvas is on screen, or is hidden only because nothing is open in it

    /// A list control, a tree or a grid passes a plain letter or digit on to the canvas's tools, and keeps the rest:
    /// the arrows, Delete, Esc, Enter and the chords. Only the footprint and symbol editors set it: the focus is often
    /// in a library list there, and a key sequence such as T Z has always started from it. Jonny's decision of
    /// 2026-12-23 (#917).
    bool doListsPassLetters = false;
};


/**
 * A key that a panel takes for itself, while the focus is in it. A panel makes one with EDA_DRAW_FRAME::AddKeyClaim.
 */
struct KEY_CLAIM
{
    wxString                                                    panel; ///< the pane that makes the claim
    std::function<bool( const KEY_PRESS&, const FOCUS_FACTS& )> takesKey;
};


/// Where a key goes.
struct KEY_ROUTE
{
    enum class TARGET
    {
        CLAIM, ///< the panel that claims it: the claim is KEY_ROUTE::claim
        LAYER_PRESET_SWITCHER,
        VIEWPORT_SWITCHER,
        NEXT_TAB,
        PREVIOUS_TAB,
        CLOSE_TAB,
        PANEL_FOCUS,      ///< back from a panel to the canvas (ACTIONS::switchPanelFocus)
        CONTROL,          ///< the focused control keeps it
        SHOWN_VIEW_TOOLS, ///< the tools of the view that is shown: the canvas's, or the 3D view's
        CANVAS_TOOLS,     ///< the drawing canvas's tools
        NOT_ROUTED        ///< menu accelerators, focus traversal, the canvas's own handler
    };

    TARGET target = TARGET::NOT_ROUTED;
    int    claim = -1; ///< index of the claim taken; -1 for any other target
};


/**
 * The one decision of where a key goes in an editor frame (#917).
 *
 * It is a pure function, so that a unit test can pin every route with no window. EDA_DRAW_FRAME::onRoutedKey asks
 * it for every editor, and EDA_DRAW_FRAME::takeClaimedKey asks it earlier for the panels' claims. The view switchers
 * are still handled between the two (PCB_BASE_EDIT_FRAME::TryBefore).
 */
class KEY_ROUTER
{
public:
    /**
     * Decide where a key goes. In order:
     *  1. a claim of the panel that has the focus. It comes before the frame's own keys, so Shift+Tab steps between the
     *     properties in the Properties panel, and does not open the viewport switcher;
     *  2. the view switchers;
     *  3. the document tabs;
     *  4. the key that leaves a panel;
     *  5. the canvas, when it has the focus: its own handler takes the key;
     *  6. the focused control, for a key it keeps;
     *  7. the tools of the view that is shown, for a function key;
     *  8. the drawing canvas's tools, for a Ctrl chord or a plain letter or digit.
     *
     * @param aClaims are the panels' claims. The first one that takes the key gets it.
     */
    static KEY_ROUTE Route( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus, const FRAME_FACTS& aFrame,
                            const std::vector<KEY_CLAIM>& aClaims = {} );

    /**
     * Which keys the control with the focus keeps in a panel, from its kind (KIUI::ControlKindOf) and what it is
     * inside.
     *
     * @param aFocus is the window with the focus; NO_KEYS for null.
     */
    static CONTROL_KEEPS KeysKeptBy( wxWindow* aFocus );

    /// Whether a control keeps a key for itself, in a frame where the lists do not pass letters.
    static bool DoesControlKeepKey( CONTROL_KEEPS aControlKeeps, const KEY_PRESS& aKey );
};

#endif // KEY_ROUTER_H

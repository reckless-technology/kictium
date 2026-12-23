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

#include <key_router.h>

#include <wx/defs.h>
#include <wx/event.h>

#include <eda_draw_frame.h>
#include <widgets/ui_common.h>


namespace
{
bool isFunctionKey( const KEY_PRESS& aKey )
{
    return aKey.keyCode >= WXK_F1 && aKey.keyCode <= WXK_F24;
}


/// Whether the Ctrl of the tab keys is held, alone or with Shift.
bool isTabModifierHeld( const KEY_PRESS& aKey, const FRAME_FACTS& aFrame )
{
    if( aFrame.isTabModifierPhysicalCtrl )
        return aKey.isPhysicalCtrlDown && !aKey.isCtrlDown && !aKey.isAltDown;

    return aKey.isCtrlDown && !aKey.isAltDown && !aKey.isMetaDown;
}


KEY_ROUTE::TARGET switcherFor( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus, const FRAME_FACTS& aFrame )
{
    if( aKey.keyCode == '`' && !aKey.isShiftDown && isTabModifierHeld( aKey, aFrame ) && aFrame.canSwitchLayerPresets )
        return KEY_ROUTE::TARGET::LAYER_PRESET_SWITCHER;

    if( aKey.keyCode != WXK_TAB )
        return KEY_ROUTE::TARGET::NOT_ROUTED;

    // With Tab, the switchers ask only for their own modifier, whatever else is held
    if( aFrame.isTabModifierPhysicalCtrl ? aKey.isPhysicalCtrlDown : aKey.isCtrlDown )
    {
        const bool doTabsOwnKey = aFrame.hasDocumentTabs && !aFocus.isInAppearancePanel;

        return !doTabsOwnKey && aFrame.canSwitchLayerPresets ? KEY_ROUTE::TARGET::LAYER_PRESET_SWITCHER
                                                             : KEY_ROUTE::TARGET::NOT_ROUTED;
    }

    if( ( aFrame.isViewportModifierAlt ? aKey.isAltDown : aKey.isShiftDown ) && aFrame.canSwitchViewports )
        return KEY_ROUTE::TARGET::VIEWPORT_SWITCHER;

    return KEY_ROUTE::TARGET::NOT_ROUTED;
}


KEY_ROUTE::TARGET tabActionFor( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus, const FRAME_FACTS& aFrame )
{
    // Closing a tab uses the shortcut modifier, on macOS too
    const bool isCtrlHeld = aKey.isCtrlDown && !aKey.isAltDown && !aKey.isMetaDown;

    // Ctrl+W arrives as the letter or as its control character, depending on the platform
    const bool isLetterW = aKey.keyCode == 'W' || aKey.keyCode == 'W' - '@';

    if( aFrame.closeTabKey == CLOSE_TAB_KEY::CTRL_F4 && isCtrlHeld && aKey.keyCode == WXK_F4 )
        return KEY_ROUTE::TARGET::CLOSE_TAB;

    if( aFrame.closeTabKey == CLOSE_TAB_KEY::CTRL_W && isCtrlHeld && !aKey.isShiftDown && isLetterW )
        return KEY_ROUTE::TARGET::CLOSE_TAB;

    if( aFrame.hasDocumentTabs && !aFocus.isInAppearancePanel && aKey.keyCode == WXK_TAB
        && isTabModifierHeld( aKey, aFrame ) )
    {
        return aKey.isShiftDown ? KEY_ROUTE::TARGET::PREVIOUS_TAB : KEY_ROUTE::TARGET::NEXT_TAB;
    }

    return KEY_ROUTE::TARGET::NOT_ROUTED;
}


bool isPlainLetterOrDigit( const KEY_PRESS& aKey )
{
    if( aKey.isShiftDown || aKey.isCtrlDown || aKey.isAltDown || aKey.isMetaDown || aKey.isPhysicalCtrlDown )
        return false;

    return ( aKey.keyCode >= 'A' && aKey.keyCode <= 'Z' ) || ( aKey.keyCode >= '0' && aKey.keyCode <= '9' );
}


/// Whether a key acts on the drawing canvas from elsewhere in the frame: a Ctrl chord, or a plain letter or digit.
bool isCanvasKey( const KEY_PRESS& aKey )
{
    if( aKey.isCtrlDown )
        return !aKey.isAltDown && aKey.keyCode != WXK_TAB; // Ctrl+Alt is AltGr, which types a character

    return isPlainLetterOrDigit( aKey );
}


/// Whether the window is a list control, a tree or a grid, or is inside one.
bool isInListTreeOrGrid( const wxWindow* aWindow )
{
    for( const wxWindow* window = aWindow; window && !window->IsTopLevel(); window = window->GetParent() )
    {
        switch( KIUI::ControlKindOf( window ) )
        {
        case KIUI::CONTROL_KIND::LIST_CONTROL:
        case KIUI::CONTROL_KIND::TREE:
        case KIUI::CONTROL_KIND::GRID: return true;
        default: break;
        }
    }

    return false;
}


/// The modifiers as wxWidgets' wxMOD_* flags.
int modifierFlags( const KEY_PRESS& aKey )
{
    return ( aKey.isShiftDown ? wxMOD_SHIFT : 0 ) | ( aKey.isCtrlDown ? wxMOD_CONTROL : 0 )
           | ( aKey.isAltDown ? wxMOD_ALT : 0 ) | ( aKey.isMetaDown ? wxMOD_META : 0 )
           | ( aKey.isPhysicalCtrlDown ? wxMOD_RAW_CONTROL : 0 );
}
} // namespace


KEY_PRESS KEY_PRESS::FromEvent( const wxKeyEvent& aEvent )
{
    KEY_PRESS key;

    key.keyCode = aEvent.GetKeyCode();
    key.isShiftDown = aEvent.ShiftDown();
    key.isCtrlDown = aEvent.ControlDown();
    key.isAltDown = aEvent.AltDown();
    key.isMetaDown = aEvent.MetaDown();

#ifdef __WXMAC__
    key.isPhysicalCtrlDown = aEvent.RawControlDown();
#endif

    return key;
}


CONTROL_KEEPS KEY_ROUTER::KeysKeptBy( wxWindow* aFocus )
{
    if( !aFocus )
        return CONTROL_KEEPS::NO_KEYS;

    const KIUI::CONTROL_TRAITS traits = KIUI::TraitsOf( KIUI::ControlKindOf( aFocus ) );

    if( traits.doesTakeText )
        return KIUI::IsInputControlEditable( aFocus ) ? CONTROL_KEEPS::TYPED_TEXT : CONTROL_KEEPS::TEXT_TO_READ;

    // A control drawn by Kictium is one that the panels' test does not know, and the tool dispatcher leaves it its keys
    const bool doesUseLetters = traits.isInputControl && !traits.doesPassLettersAndChords;

    if( KIUI::IsKeyConsumerFocused( aFocus ) )
    {
        // Not a choice that is open in a grid's cell
        if( !doesUseLetters && isInListTreeOrGrid( aFocus ) )
            return CONTROL_KEEPS::LIST_KEYS;

        // Of the controls that keep keys, only a property grid with no editor open lets the undo chord go
        return KIUI::IsKeyConsumerFocused( aFocus, 'Z', wxMOD_CONTROL ) ? CONTROL_KEEPS::NAVIGATION
                                                                        : CONTROL_KEEPS::PROPERTY_GRID_KEYS;
    }

    return doesUseLetters ? CONTROL_KEEPS::NAVIGATION : CONTROL_KEEPS::NO_KEYS;
}


bool KEY_ROUTER::DoesControlKeepKey( CONTROL_KEEPS aControlKeeps, const KEY_PRESS& aKey )
{
    switch( aControlKeeps )
    {
    case CONTROL_KEEPS::NO_KEYS: return false;
    case CONTROL_KEEPS::TYPED_TEXT: return true;
    case CONTROL_KEEPS::TEXT_TO_READ:
    case CONTROL_KEEPS::NAVIGATION:
    case CONTROL_KEEPS::LIST_KEYS: return !isFunctionKey( aKey );
    case CONTROL_KEEPS::PROPERTY_GRID_KEYS:
        return !isFunctionKey( aKey ) && KIUI::DoesPropertyGridKeepKey( false, aKey.keyCode, modifierFlags( aKey ) );
    }

    return false;
}


KEY_ROUTE KEY_ROUTER::Route( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus, const FRAME_FACTS& aFrame,
                             const std::vector<KEY_CLAIM>& aClaims )
{
    using TARGET = KEY_ROUTE::TARGET;

    if( !aFocus.panel.IsEmpty() )
    {
        for( size_t ii = 0; ii < aClaims.size(); ++ii )
        {
            if( aClaims[ii].panel == aFocus.panel && aClaims[ii].takesKey( aKey, aFocus ) )
                return { TARGET::CLAIM, static_cast<int>( ii ) };
        }
    }

    if( const TARGET switcher = switcherFor( aKey, aFocus, aFrame ); switcher != TARGET::NOT_ROUTED )
        return { switcher };

    if( const TARGET tabAction = tabActionFor( aKey, aFocus, aFrame ); tabAction != TARGET::NOT_ROUTED )
        return { tabAction };

    if( aFocus.isOnShownCanvas )
        return { TARGET::NOT_ROUTED };

    if( !aFocus.panel.IsEmpty()
        && EDA_DRAW_FRAME::IsHotKeyPress( aFrame.panelFocusHotKey, aKey.keyCode, aKey.isShiftDown, aKey.isCtrlDown,
                                          aKey.isAltDown ) )
    {
        return { TARGET::PANEL_FOCUS };
    }

    const bool doesListPassKey = aFrame.doListsPassLetters && aFocus.controlKeeps == CONTROL_KEEPS::LIST_KEYS
                                 && isPlainLetterOrDigit( aKey );

    if( !doesListPassKey && DoesControlKeepKey( aFocus.controlKeeps, aKey ) )
        return { TARGET::CONTROL };

    if( isFunctionKey( aKey ) )
        return { aFrame.hasShownViewTools ? TARGET::SHOWN_VIEW_TOOLS : TARGET::NOT_ROUTED };

    if( isCanvasKey( aKey ) && aFrame.isDrawingCanvasShown )
        return { TARGET::CANVAS_TOOLS };

    return { TARGET::NOT_ROUTED };
}

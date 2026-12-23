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

#ifndef DOCUMENT_TAB_KEY_ROUTING_H
#define DOCUMENT_TAB_KEY_ROUTING_H

#include <wx/event.h>

/**
 * Who owns Ctrl+Tab and Ctrl+Shift+Tab in an editor frame.
 *
 * A frame with document or footprint tabs gives the keys to the tabs, except while the keyboard focus is inside the
 * Appearance panel, where they cycle the layer presets as they always did. A frame without tabs never gives them
 * away. The rule is a pure function so a unit test pins it without a display or a key state: the frame's key hooks
 * (PCB_BASE_EDIT_FRAME::TryBefore, FOOTPRINT_EDIT_FRAME::OnTabCharHook) ask it. The PCB editor's tabs ask KEY_ROUTER,
 * which has the same rule (#917).
 *
 * @param aFrameHasTabs is true when the frame has document or footprint tabs.
 * @param aIsFocusInAppearancePanel is true when the keyboard focus is in the Appearance panel or one of its children.
 * @return true when the tabs take the key, false when the layer-preset switcher (or the panel) keeps it.
 */
inline bool DocumentTabsOwnTabKey( bool aFrameHasTabs, bool aIsFocusInAppearancePanel )
{
    return aFrameHasTabs && !aIsFocusInAppearancePanel;
}


/**
 * Whether a key event's modifiers are the document-tab modifier alone (Ctrl; Shift is allowed and reverses direction).
 *
 * On macOS wxKeyEvent::ControlDown() is the Command key, and Cmd+Tab is the system application switcher, which never
 * reaches the application: Ctrl+Tab, the physical Control key, is the macOS tab convention and what the layer-preset
 * switcher already uses (PRESET_SWITCH_KEY is WXK_RAW_CONTROL there).
 */
inline bool IsDocumentTabModifier( const wxKeyEvent& aEvent )
{
#ifdef __WXMAC__
    return aEvent.RawControlDown() && !aEvent.ControlDown() && !aEvent.AltDown();
#else
    return aEvent.ControlDown() && !aEvent.AltDown() && !aEvent.MetaDown();
#endif
}


/// The key that opens the layer-preset switcher with the modifier held (Ctrl+`, the physical Control key on macOS).
constexpr int PRESET_SWITCHER_STEP_KEY = '`';


/**
 * Whether a key event is the layer-preset switcher's own key: the backquote with Ctrl alone held.
 *
 * Ctrl+Tab belongs to the document tabs; the switcher has Ctrl+` so that both work from anywhere. Plain ` (Highlight
 * Net) and Alt+` (Toggle Net Highlight) are other keys and never match. The modifier is read from the event itself, so
 * no key-state query and no timing is involved. On macOS it is the physical Control key, because Cmd+` is the system's
 * window cycling.
 */
inline bool IsLayerPresetSwitcherKey( const wxKeyEvent& aEvent )
{
    return aEvent.GetKeyCode() == PRESET_SWITCHER_STEP_KEY && !aEvent.ShiftDown() && IsDocumentTabModifier( aEvent );
}


/**
 * Recognizes the echo of the key that opened a view switcher, so it can be dropped.
 *
 * On Windows the key-down that opens a switcher is processed again only after the switcher has closed, when the
 * modifier is already up: it comes back as a key-down event and then the character Windows makes of it (a plain ` that
 * runs Highlight Net, or a Tab), neither with the opening event's timestamp. wxWidgets raises every real press first as
 * a char hook event, and the echo never is one: so a key-down or character of the opening key, with no char hook of
 * its own before it, is the echo. On the other platforms no echo arrives and the next real press ends the watch.
 */
class VIEW_SWITCHER_KEY_ECHO
{
public:
    /// The key events the rule tells apart.
    enum class KIND
    {
        CHAR_HOOK, ///< wxEVT_CHAR_HOOK, raised first for every real press
        KEY_DOWN,  ///< wxEVT_KEY_DOWN
        CHAR       ///< wxEVT_CHAR
    };

    /**
     * Start watching for the echo of the key that opened a switcher.
     *
     * @param aKeyCode is the opening event's key code.
     */
    void Watch( int aKeyCode ) { m_keyCode = aKeyCode; }

    /// Whether an echo is still being watched for.
    bool IsWatching() const { return m_keyCode != 0; }

    /**
     * Whether a key event is the opening key's echo. A char hook (a real press), a key of another code or the echo's
     * character ends the watch; a modifier key on its own leaves it.
     *
     * @param aKind is the event's kind.
     * @param aKeyCode is the event's key code.
     * @param aIsModifierKey is true for a modifier key on its own (Ctrl, Shift, Alt), whose auto-repeat says nothing
     *                       about the key that opened the switcher.
     * @return true when the event is the echo and must be dropped.
     */
    bool IsEcho( KIND aKind, int aKeyCode, bool aIsModifierKey )
    {
        if( !IsWatching() || aIsModifierKey )
            return false;

        if( aKind == KIND::CHAR_HOOK || aKeyCode != m_keyCode )
        {
            m_keyCode = 0;
            return false;
        }

        if( aKind == KIND::CHAR )
            m_keyCode = 0;

        return true;
    }

private:
    int m_keyCode = 0; ///< the key that opened the switcher; 0 when nothing is watched
};

#endif // DOCUMENT_TAB_KEY_ROUTING_H

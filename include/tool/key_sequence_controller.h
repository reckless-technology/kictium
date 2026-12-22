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

#ifndef KEY_SEQUENCE_CONTROLLER_H
#define KEY_SEQUENCE_CONTROLLER_H

#include <key_sequence.h>

#include <wx/event.h>
#include <wx/timer.h>
#include <wx/weakref.h>

class ACTION_MENU;
class TOOL_ACTION;
class TOOL_EVENT;
class TOOL_MANAGER;
class KEY_SEQUENCE_POPUP;
class wxActivateEvent;
class wxMenuItem;


/**
 * Runs the key sequences of one tool manager (Altium-style note, #key-sequences): the state machine, the hint timer,
 * the keys shown in the status bar and the hint popup.
 *
 * The tool manager makes one the first time a root action runs; until then none exists and key dispatch is KiCad's
 * own path.
 */
class KEY_SEQUENCE_CONTROLLER : public wxEvtHandler
{
public:
    explicit KEY_SEQUENCE_CONTROLLER( TOOL_MANAGER* aToolManager );
    ~KEY_SEQUENCE_CONTROLLER() override;

    /**
     * A root action ran: enter the pending state at its menu, or run the entry the frame lends its letter to (#952).
     * False when the frame has neither, so the key it came from is not consumed.
     */
    bool Begin( const TOOL_ACTION& aRoot );

    bool IsPending() const { return m_engine.IsPending(); }

    /**
     * Offer an event to a pending sequence: a key press, `Esc`, or a mouse button (which abandons the sequence).
     *
     * @return true when the event is consumed.
     */
    bool Handle( const TOOL_EVENT& aEvent );

    /// Abandon a pending sequence.
    void Cancel();

    /// The engine, for the tests of the whole path
    KEY_SEQUENCE& Engine() { return m_engine; }

    /// The hint delay in force, in milliseconds: the setting, which is 0 for "at once".
    static int HintDelayMilliseconds();

    /**
     * Whether the hint is a window the program draws and not a native menu.
     *
     * True on macOS, whose native menu runs a modal loop that gives the engine no keys and fires a bare-letter key
     * equivalent anywhere in its tree. Elsewhere the native menu is used, because its mnemonics work. Setting the
     * environment variable `KICAD_KEY_SEQUENCE_POPUP` to `1` forces the window on any platform, for tests and for
     * trying it on Linux; `0` forces the native menu.
     */
    static bool UsesPopupWindow();

protected:
    /// Show \a aMenu at the cursor and wait until it closes. A test replaces it: a native menu is a modal loop.
    virtual void popUpMenu( ACTION_MENU& aMenu );

private:
    void onTimer( wxTimerEvent& aEvent );
    void onHintDue( unsigned aToken );
    void afterEngineChange();
    void showStatus();
    void restoreStatus();
    void showHint( const MENU_DEF& aNode );
    void showPopup( const MENU_DEF& aNode );
    void hidePopup();
    void onFrameActivate( wxActivateEvent& aEvent );

    /// Act on what the engine answered to a key (typed, or clicked in the popup): run the action, or note the rest.
    bool applyResult( const KEY_SEQUENCE_RESULT& aResult, int aKeyCode );

    /// The items the frame's menu bar has for the slot \a aSlot, with their state brought up to date as opening the
    /// menu does
    std::vector<wxMenuItem*> slotItems( const std::string& aSlot ) const;

    /**
     * Choose what fills the slot \a aSlot (#975): send its one item's own event, as a click does, or show its submenu,
     * or its items when there are several. An empty slot and a disabled item do nothing. The event can close the frame
     * and this controller with it, so nothing may follow it.
     */
    void runSlot( const std::string& aSlot );

    /// A row of the popup was clicked: the same as typing its letter.
    void typeLetter( wxUniChar aLetter );

    TOOL_MANAGER* m_toolManager;
    KEY_SEQUENCE  m_engine;
    wxTimer       m_timer;
    unsigned      m_timerToken = 0;
    bool          m_isStatusShown = false;

    wxWeakRef<KEY_SEQUENCE_POPUP> m_popup; ///< made when first needed; the frame owns it
    bool                          m_isFrameBound = false;
};

#endif // KEY_SEQUENCE_CONTROLLER_H

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef HOTKEYS_BASIC_H
#define HOTKEYS_BASIC_H

#include <hotkey_defaults.h>
#include <wx/string.h>
#include <map>
#include <vector>

#define EESCHEMA_HOTKEY_NAME wxT( "Eeschema" )
#define PCBNEW_HOTKEY_NAME wxT( "PcbNew" )

// A define to allow translation of Hot Key message Info in hotkey help menu
// We do not want to use the _( x ) usual macro from wxWidgets, which calls wxGetTranslation(),
// because the English string is used in key file configuration
// The translated string is used only when displaying the help window.
// Therefore translation tools have to use the "_" and the "_HKI" prefix to extract
// strings to translate
#include <i18n_utility.h> // _HKI definition

class TOOL_ACTION;
class TOOL_MANAGER;
class EDA_BASE_FRAME;


/*
 * Keep these out of the ASCII range, and out of the WXK range
 */
#define PSEUDO_WXK_CLICK 400
#define PSEUDO_WXK_DBLCLICK 401
#define PSEUDO_WXK_WHEEL 402

/**
 * Return the key code from its user-friendly key name (ie: "Ctrl+M").
 */
int KeyCodeFromKeyName( const wxString& keyname );

/**
 * Return the key name from the key code.
 *
 * Only some wxWidgets key values are handled for function key ( see hotkeyNameList[] )
 *
 * @param aKeycode key code (ASCII value, or wxWidgets value for function keys).
 * @param aIsFound a pointer to a bool to return true if found, or false. an be nullptr default).
 * @return the key name in a wxString.
 */
wxString KeyNameFromKeyCode( int aKeycode, bool* aIsFound = nullptr );

/**
 * In menus we can add a hot key, or an accelerator, or sometimes just a comment.
 *
 * Hot keys can perform actions using the current mouse cursor position and accelerators perform
 * the same action as the associated menu.
 *
 * A comment is used in tool tips for some tools (zoom ..) to show the hot key that performs
 * this action
 */
enum HOTKEY_ACTION_TYPE
{
    IS_HOTKEY,
    IS_COMMENT
};

/**
 * @param aText the base text on which to append the hotkey.
 * @param aHotKey the hotkey keycode.
 * @param aStyle #IS_HOTKEY to add \<tab\>\<keyname\> (shortcuts in menus, same as hotkeys).
 *               #IS_COMMENT to add \<spaces\>\<(keyname)\> mainly in tool tips.
 */
wxString AddHotkeyName( const wxString& aText, int aHotKey, HOTKEY_ACTION_TYPE aStyle = IS_HOTKEY );

/**
 * Display the current hotkey list.
 *
 * @param aFrame current active frame.
 */
void DisplayHotkeyList( EDA_BASE_FRAME* aFrame );

/**
 * Read a hotkey config file into a map.
 *
 * If \a aFileName is empty it will read in the default hotkeys file.
 */
void ReadHotKeyConfig( const wxString& aFileName, std::map<std::string, std::pair<int, int>>& aHotKeys );

/**
 * Read a hotkey config file into a map from text in the same format.
 */
void ParseHotKeyConfig( const wxString& aText, std::map<std::string, std::pair<int, int>>& aHotKeys );

/**
 * Read a hotkey config file into a list of actions.
 *
 * If \a aFileName is empty it will read in the user hotkeys file.
 */
void ReadHotKeyConfigIntoActions( const wxString& aFileName, std::vector<TOOL_ACTION*>& aActions,
                                  const std::string& aEditorScope = std::string() );

/**
 * Update the hotkeys config file with the hotkeys from the given actions map.
 *
 * If \a aFileName is empty it will write the user hotkeys file.
 */
int WriteHotKeyConfig( const std::vector<TOOL_ACTION*>& aActions, const wxString& aFileName = wxEmptyString );

/// The legacy hotkey files' keys by legacy name, one map for each editor whose file holds them.
struct LEGACY_HOTKEY_MAPS
{
    std::map<std::string, int> m_eeschema;
    std::map<std::string, int> m_pcbnew;
};

/**
 * Read the legacy hotkey files of the schematic and PCB editors.
 */
LEGACY_HOTKEY_MAPS ReadLegacyHotkeyMaps();

/**
 * The defaults of an action: its compiled default, then the legacy file of its editor (chosen by the action name's
 * prefix), then the default table. The user's file is not applied.
 *
 * @param aEditorScope is the editor the keys are for, as ApplyHotKeyLayer() takes it.
 */
std::pair<int, int> ResolveDefaultHotKeys( const TOOL_ACTION& aAction, const DEFAULT_HOTKEY_LAYER& aLayer,
                                           const LEGACY_HOTKEY_MAPS& aLegacyMaps,
                                           const std::string&        aEditorScope = std::string() );

/**
 * Write the user's hotkey file: only the actions whose keys differ from the defaults, so a later change to the default
 * table reaches every action the user never changed. An action the user unbound is written with empty keys; one set
 * back to its default is removed from the file.
 *
 * @param aFileName is the file to write; when empty it is the user file.
 */
int WriteUserHotKeyConfig( const std::vector<TOOL_ACTION*>& aActions, const DEFAULT_HOTKEY_LAYER& aLayer,
                           const LEGACY_HOTKEY_MAPS& aLegacyMaps, const wxString& aFileName = wxEmptyString,
                           const std::string& aEditorScope = std::string() );

/**
 * Whether a menu item may carry \a aHotKey as a native accelerator (a key equivalent). On macOS a native key
 * equivalent runs its menu item before the key reaches KiCad's own dispatch, so a bare key (no Cmd, Ctrl or Alt;
 * Shift alone does not count) would run its global action even where the default table gives that key another meaning
 * while a command runs (a context alias) or only when no command runs (a hotkey condition). Such a key is therefore
 * only shown in the label, and always reaches `ACTION_MANAGER::RunHotKey`. Other platforms, and every key with Cmd,
 * Ctrl or Alt, keep their native accelerators.
 *
 * @param aIsMacOS whether this is macOS; the callers pass the platform they were built for.
 */
bool IsNativeMenuAccelerator( int aHotKey, bool aIsMacOS );

/// What a key does to the text of an editor that has the focus.
enum class TEXT_HISTORY_KEY
{
    NONE,
    UNDO,
    REDO
};

/**
 * Whether a menu accelerator is a text editor's own undo or redo (Ctrl+Z, Ctrl+Y, Ctrl+Shift+Z; Cmd on macOS). A menu
 * item's accelerator is registered with the toolkit once the item has its key text (#755), and it then takes the key
 * from a text editor that has the focus, which must undo its own text rather than run Edit > Undo on the board.
 *
 * @param aKeyCode the accelerator's key code.
 * @param aFlags the accelerator's modifiers, a combination of wxACCEL_CTRL, wxACCEL_SHIFT and wxACCEL_ALT.
 */
TEXT_HISTORY_KEY TextHistoryKeyOf( int aKeyCode, int aFlags );

/**
 * The label of a menu item whose key is shown as text rather than as a native accelerator: \a aPlainLabel with
 * any accelerator part (after a tab) removed, then the key's name in parentheses, as "3D Viewer (3)". An empty
 * \a aKeyName gives the plain label alone.
 */
wxString MenuLabelWithKeyText( const wxString& aPlainLabel, const wxString& aKeyName );

/**
 * The name of a key as a menu label shows it in text (see MenuLabelWithKeyText()): KeyNameFromKeyCode()'s, with the
 * page keys spelled out as the keyboard labels them, "Page Up" and "Page Down", where the hotkey file and the hotkey
 * editor write "PgUp" and "PgDn" (#188).
 */
wxString MenuKeyText( int aHotKey );

/**
 * Read hotkey configuration for a given app.
 *
 * @param aFilename the filename to save the hotkeys as.
 * @param aMap The list of keycodes mapped by legacy property names.
 * @return 1 on success, 0 on failure.
*/
int ReadLegacyHotkeyConfigFile( const wxString& aFilename, std::map<std::string, int>& aMap );

/**
 * Read configuration data and fill the current hotkey list with hotkeys.
 *
 * @param aAppname the value of the app's m_FrameName.
 * @param aMap The list of keycodes mapped by legacy property names.
 */
int ReadLegacyHotkeyConfig( const wxString& aAppname, std::map<std::string, int>& aMap );

#endif // HOTKEYS_BASIC_H

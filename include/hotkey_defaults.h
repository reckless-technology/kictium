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

#ifndef HOTKEY_DEFAULTS_H
#define HOTKEY_DEFAULTS_H

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <wx/string.h>

class TOOL_ACTION;


/// Action name to primary and alternate key, the shape of a hotkey file.
using HOTKEY_BINDING_MAP = std::map<std::string, std::pair<int, int>>;


/**
 * The default hotkey table's contribution to hotkey resolution, built once per update from the embedded table
 * (common/interaction/default.hotkeys).
 */
struct DEFAULT_HOTKEY_LAYER
{
    HOTKEY_BINDING_MAP m_bindings;  ///< what the table binds, by action name
    std::set<int>      m_takenKeys; ///< every key the table binds, in any editor

    /// The keys the table binds, by the scope of the action that binds them: the action name up to and including its
    /// first dot ("common.", "sch.", "pcb."). A `common.` action is in every editor, so its key is taken there;
    /// an editor's own action takes its key in that editor only.
    std::map<std::string, std::set<int>> m_takenKeysByScope;
};


/// The user's hotkey file without its directory: `user.kictium.hotkeys`, the one user file.
wxString UserHotKeyFileName();

/// The user's hotkey file's name before #899, `user.altium.hotkeys`: read until the next save, never written or
/// removed.
wxString EarlierUserHotKeyFileName();

/// The user's hotkey file, in \a aDirectory or, when that is empty, the user settings directory: where it is written.
wxString UserHotKeyFilePath( const wxString& aDirectory = wxEmptyString );

/**
 * The user's hotkey file to read, in \a aDirectory or, when that is empty, the user settings directory: the file under
 * its present name when there is one, else the file under its earlier name when there is one (#899), else the present
 * name. A save writes the present name only, and leaves the earlier file in place, for an earlier build to find.
 */
wxString UserHotKeyFileToRead( const wxString& aDirectory = wxEmptyString );

/// The embedded default hotkey table, in the `user.hotkeys` format.
std::string DefaultHotKeyTableText();

/// Read a table in the `user.hotkeys` format, ignoring blank lines and lines that start with `#`.
void ParseHotKeyTable( const std::string& aText, HOTKEY_BINDING_MAP& aBindings );

/// A table's key names in this platform's spelling. The tables say `Ctrl+` and `Alt+`; on macOS the hotkey file says
/// `Cmd+` and `Option+`, and KeyCodeFromKeyName() reads no `Alt+` there.
std::string PlatformKeyNames( const std::string& aTableText );

/// A table's key names as macOS spells them (`Ctrl+` as `Cmd+`, `Alt+` as `Option+`), on any platform.
std::string MacKeyNames( const std::string& aTableText );

/// The layer of the embedded default table.
DEFAULT_HOTKEY_LAYER BuildDefaultHotKeyLayer();

/// The layer made from a table given as text, for tests and for tools that read a table from elsewhere.
DEFAULT_HOTKEY_LAYER BuildHotKeyLayerFromText( const std::string& aTableText );

/**
 * The defaults for one action: the layering that follows the compiled (or legacy) keys.
 *
 * The table's binding wins. An action the table does not name keeps \a aBaseKeys, except that a key the table
 * binds elsewhere in its scope is removed from it (0 in that slot), so the table's keys never fight a compiled
 * default. The scopes of a key are the action's: a key bound by a `common.` action is taken in every editor, and a
 * key bound by an `eeschema.` or `pcbnew.` action in that editor only. An action of an editor loses the keys of
 * `common.` and of its own editor; a `common.` action, which is in every editor, loses the keys of `common.` and of
 * the editor it is resolved for (\a aEditorScope, as "sch."), or those of every editor when that is empty
 * (a hotkey editor that lists the actions of several).
 *
 * An action of the active tool (\a aIsContextAction) keeps its key where a root takes it, because inside its command
 * it wins: Altium's rule that in-command keys win, which is why the roots are real actions (note, #key-sequences). Only
 * a table entry for the action itself changes it.
 */
std::pair<int, int> ApplyHotKeyLayer( const DEFAULT_HOTKEY_LAYER& aLayer, const std::string& aActionName,
                                      std::pair<int, int> aBaseKeys, const std::string& aEditorScope = std::string(),
                                      bool aIsContextAction = false );

/// The scope of an action name: up to and including its first dot ("common."), or empty for a name with none.
std::string HotKeyScopeOf( const std::string& aActionName );

/**
 * The action names of a layer's table that are in none of \a aActions.
 *
 * Only names that begin with one of \a aNamePrefixes are checked ("common.", "sch."), because each QA
 * executable links only its own editor's actions.
 */
std::vector<std::string> UnregisteredActionNames( const DEFAULT_HOTKEY_LAYER&      aLayer,
                                                  const std::vector<TOOL_ACTION*>& aActions,
                                                  const std::vector<std::string>&  aNamePrefixes );

#endif // HOTKEY_DEFAULTS_H

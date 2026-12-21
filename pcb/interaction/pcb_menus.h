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

#ifndef PCB_MENUS_H
#define PCB_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The PCB editor's menu bar as a tree (Altium-style note, #menus-as-data; the sequences it was made from are
 * altium-style-history.md#pcb-sequences). Built on each call, so the labels follow the language.
 */
MENU_DEF PcbMenuBar();

/// The Place menu of the tree (the `P` sequence), which the right-click menu's Place submenu is too.
MENU_DEF PcbPlaceMenu();

/// The Align menu of the tree (the `A` sequence), which the right-click menu's Align submenu is too.
MENU_DEF PcbAlignMenu();

/// Edit > DeSelect of the tree (the `X` sequence, and the keys-only copy under `E`), which the footprint editor's tree
/// shares.
MENU_DEF PcbDeselectMenu( wxUniChar aKey, const wxString& aLabel );

/// The same entries as Edit > Align under the mnemonic G, for the keys only: Altium's E G
MENU_DEF PcbAlignKeysMenu();

/**
 * What the note's PCB table has that the tree leaves out on purpose: the entries marked "new" or "-", the ones that
 * belong to the footprint editor, and the aliases of an entry the tree already has.
 */
const std::vector<MENU_OMISSION>& PcbMenuOmissions();

/// The key-sequence roots of the PCB editor: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& PcbSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace PCB_MENU_SLOT
{
/// View > Layer Preset Switcher, which the frame makes on macOS only (#497)
constexpr const char* LAYER_PRESET_SWITCHER = "layer-preset-switcher";
constexpr const char* OPEN_RECENT = "open-recent";
constexpr const char* EXIT = "exit";
constexpr const char* EXPORT_NETLIST = "export-netlist";
constexpr const char* PLUGINS = COMMON_MENU_SLOT::PLUGINS;
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
/// View > Next Tab and Previous Tab, which the frame makes on macOS only (#493)
constexpr const char* DOCUMENT_TABS = "document-tabs";
} // namespace PCB_MENU_SLOT

#endif // PCB_MENUS_H

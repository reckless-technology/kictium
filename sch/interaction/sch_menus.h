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

#ifndef SCH_MENUS_H
#define SCH_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The schematic editor's menu bar, as a tree (Altium-style note, #menus-as-data; the sequences it was made from are
 * altium-style-history.md#schematic-sequences). Built on each call, so the labels follow the language.
 */
MENU_DEF SchMenuBar();

/// The Place menu of the tree (the `P` sequence), which the right-click menu's Place submenu is too.
MENU_DEF SchPlaceMenu();

/// The Align menu of the tree (the `A` sequence), which the right-click menu's Align submenu is too.
MENU_DEF SchAlignMenu();

/// The same entries as Edit > Align under the mnemonic G, for the keys only: Altium's E G
MENU_DEF SchAlignKeysMenu();

/**
 * What the note's schematic table has that the tree leaves out on purpose: the entries marked "new" or "-", and the
 * aliases of an entry the tree already has.
 */
const std::vector<MENU_OMISSION>& SchMenuOmissions();

/// The key-sequence roots of the schematic editor: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SchSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace SCH_MENU_SLOT
{
constexpr const char* OPEN_RECENT = "open-recent";
constexpr const char* EXIT = "exit";
constexpr const char* PLUGINS = COMMON_MENU_SLOT::PLUGINS;
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
/// View > Next Tab and Previous Tab, which the frame makes on macOS only (#1028)
constexpr const char* DOCUMENT_TABS = "document-tabs";
} // namespace SCH_MENU_SLOT

#endif // SCH_MENUS_H

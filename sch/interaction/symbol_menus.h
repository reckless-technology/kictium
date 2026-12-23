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

#ifndef SYMBOL_MENUS_H
#define SYMBOL_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The symbol editor's menu bar as a tree (Altium-style note, #menus-as-data and #symbol-editor): Altium's SchLib editor
 * has the schematic editor's menus without Design and Simulate. The frame adds Help. Built on each call, so the labels
 * follow the language.
 */
MENU_DEF SymbolMenuBar();

/**
 * Entries of Altium's SchLib editor that have no counterpart in KiCad, or whose behavior is still to be recorded, so a
 * test can tell a decision from a loss.
 */
const std::vector<MENU_OMISSION>& SymbolMenuOmissions();

/// The key-sequence roots of the symbol editor: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SymbolSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace SYMBOL_MENU_SLOT
{
constexpr const char* CLOSE = "close";
constexpr const char* PLUGINS = COMMON_MENU_SLOT::PLUGINS;
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
constexpr const char* MODES = "modes"; ///< Tools > Mode ▸: the symbol's modes (body styles), built as the menu opens
/// View > Next Tab and Previous Tab, which the frame makes on macOS only (#1028)
constexpr const char* DOCUMENT_TABS = "document-tabs";
} // namespace SYMBOL_MENU_SLOT

#endif // SYMBOL_MENUS_H

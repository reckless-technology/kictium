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

#ifndef KICAD_MANAGER_MENUS_H
#define KICAD_MANAGER_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

// This file and its .cpp name actions only, never the frame: qa_common compiles them to walk the tree without the
// project manager (#902)

/**
 * The project manager's menu bar as a tree (Altium-style note, #menus-as-data). Built on each call, so the labels
 * follow the language and the entries shown only with git on or with the demos installed follow the state. The help
 * menu is not in it: the frame appends that.
 */
MENU_DEF KicadManagerMenuBar();

/// The key-sequence roots of the project manager: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& KicadManagerSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace KICAD_MANAGER_MENU_SLOT
{
constexpr const char* OPEN_RECENT = "open-recent";
constexpr const char* IMPORT_PROJECT = "import-project";
constexpr const char* QUIT = "quit";
constexpr const char* EDIT_ADVANCED_CONFIG = "edit-advanced-config";
constexpr const char* COMPARE_PROJECT_BRANCHES = "compare-project-branches";
constexpr const char* EDIT_LOCAL_FILE = "edit-local-file";
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
} // namespace KICAD_MANAGER_MENU_SLOT

/// Clone Project from Repository is shown: git is on in the common settings
bool IsGitMenuEntryShown();

/// Open Demo Project is shown: the stock demos are installed
bool IsDemoMenuEntryShown();

#endif // KICAD_MANAGER_MENUS_H

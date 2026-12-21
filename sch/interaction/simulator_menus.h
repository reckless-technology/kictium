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

#ifndef SIMULATOR_MENUS_H
#define SIMULATOR_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The simulator's menu bar as a tree (Altium-style note, #menus-as-data). Built on each call, so the labels follow the
 * language. The help menu is not in it: the frame appends that.
 */
MENU_DEF SimulatorMenuBar();

/// The key-sequence roots of the simulator: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& SimulatorSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace SIMULATOR_MENU_SLOT
{
constexpr const char* CLOSE = "close";
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
} // namespace SIMULATOR_MENU_SLOT

#endif // SIMULATOR_MENUS_H

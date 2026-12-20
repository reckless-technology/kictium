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

#ifndef GERBVIEW_MENUS_H
#define GERBVIEW_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The Gerber viewer's menu bar as a tree (Altium-style note, #menus-as-data). Built on each call, so the labels follow
 * the language. The help menu is not in it: the frame appends that.
 */
MENU_DEF GerbviewMenuBar();

/// The key-sequence roots of the Gerber viewer: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& GerbviewSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace GERBVIEW_MENU_SLOT
{
constexpr const char* OPEN_RECENT_GERBER = "open-recent-gerber";
constexpr const char* OPEN_RECENT_DRILL = "open-recent-drill";
constexpr const char* OPEN_RECENT_JOB = "open-recent-job";
constexpr const char* OPEN_RECENT_ZIP = "open-recent-zip";
constexpr const char* EXIT = "exit";
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
} // namespace GERBVIEW_MENU_SLOT

#endif // GERBVIEW_MENUS_H

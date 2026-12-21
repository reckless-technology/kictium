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

#ifndef SCH_CONTEXT_MENU_H
#define SCH_CONTEXT_MENU_H

#include <menu_def.h>

class SCH_EDIT_FRAME;
class SCH_SELECTION_TOOL;

/**
 * The schematic editor's idle right-click menu, as a tree (Altium-style note, #menus-as-data,
 * and altium-style-history.md#right-click-menus).
 * Each node's condition is the one the tools' own menus use for the same action. A slot names a submenu that the tools
 * build at run time (the units of a symbol, the pin helpers): the selection tool fills it with that menu.
 *
 * Built on each call, so the labels follow the language. Both arguments may be null, as in a test: conditions that read
 * the frame or the tool then answer false.
 */
MENU_DEF SchContextMenu( SCH_EDIT_FRAME* aFrame, SCH_SELECTION_TOOL* aSelectionTool );

/// The names of the slots that show submenus KiCad's tools build at run time. Each submenu carries its slot's name
/// (ACTION_MENU::SetSlotName()), which FindSlotSubMenu() matches; the names are the submenus' untranslated titles.
namespace SCH_CONTEXT_SLOT
{
constexpr const char* SYMBOL_UNIT = "Symbol Unit";
constexpr const char* BODY_STYLE = "Body Style";
constexpr const char* PIN_FUNCTION = "Pin Function";
constexpr const char* PIN_HELPERS = "Pin Helpers";
constexpr const char* NET_CHAIN = "Net Chain...";
constexpr const char* BUS_UNFOLD = "Unfold from Bus";
} // namespace SCH_CONTEXT_SLOT

#endif // SCH_CONTEXT_MENU_H

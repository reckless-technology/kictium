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

#ifndef PCB_CONTEXT_MENU_H
#define PCB_CONTEXT_MENU_H

#include <menu_def.h>

class PCB_EDIT_FRAME;
class PCB_SELECTION_TOOL;

/**
 * The PCB editor's idle right-click menu, as a tree (Altium-style note, #menus-as-data; Altium's own menu as it was
 * captured is altium-style-history.md#right-click-menus). It has two forms, told apart by the selection: with nothing
 * under the cursor, routing, Place and the clipboard; over an object, a fixed order of submenus whose entries come and
 * go with the kind of object. Each node's condition is the one KiCad's own menu uses for the same action. A slot names
 * a submenu that the tools build at run time: the selection tool fills it with that menu.
 *
 * Built on each call, so the labels follow the language. Both arguments may be null, as in a test: conditions that read
 * the frame or the tool then answer false.
 */
MENU_DEF PcbContextMenu( PCB_EDIT_FRAME* aFrame, PCB_SELECTION_TOOL* aSelectionTool );

/// The names of the slots that show submenus KiCad's tools build at run time. Each submenu carries its slot's name
/// (ACTION_MENU::SetSlotName()), which FindSlotSubMenu() matches; the names are the submenus' untranslated titles.
namespace PCB_CONTEXT_SLOT
{
constexpr const char* NET_CHAINS = "Net Chains...";
constexpr const char* VIOLATIONS = "Violations";
} // namespace PCB_CONTEXT_SLOT

#endif // PCB_CONTEXT_MENU_H

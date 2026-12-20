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

#ifndef FOOTPRINT_MENUS_H
#define FOOTPRINT_MENUS_H

#include <utility>
#include <vector>

#include <menu_def.h>

/**
 * The footprint editor's menu bar as a tree (Altium-style note, #menus-as-data and #panels-and-toolbars): Altium's
 * PcbLib editor has File, Edit, View, Project, Place, Tools, Reports, Window and Help, with no Design and no Route
 * menu. The frame adds Help. Built on each call, so the labels follow the language.
 */
MENU_DEF FootprintMenuBar();

/**
 * Entries of Altium's PcbLib editor that have no counterpart in KiCad, or that are a later piece of the work (the IPC
 * Compliant Footprint Wizard and its batch generator need IPC-7351 land patterns), so a test can tell a decision from
 * a loss.
 */
const std::vector<MENU_OMISSION>& FootprintMenuOmissions();

/// The key-sequence roots of the footprint editor: each root action and the mnemonic of the menu it opens
const std::vector<std::pair<const TOOL_ACTION*, wxUniChar>>& FootprintSequenceRoots();

/// The slots in the tree that the frame fills in (see MENU_SLOT_FILLER).
namespace FOOTPRINT_MENU_SLOT
{
/// View > Layer Preset Switcher, which the frame makes on macOS only (#497)
constexpr const char* LAYER_PRESET_SWITCHER = "layer-preset-switcher";
constexpr const char* EXPORT_PNG = "export-png";
constexpr const char* CLOSE = "close";
constexpr const char* PLUGINS = COMMON_MENU_SLOT::PLUGINS;
constexpr const char* LANGUAGES = COMMON_MENU_SLOT::LANGUAGES;
/// View > Next Tab and Previous Tab, which the frame makes on macOS only (#493)
constexpr const char* DOCUMENT_TABS = "document-tabs";
} // namespace FOOTPRINT_MENU_SLOT

#endif // FOOTPRINT_MENUS_H

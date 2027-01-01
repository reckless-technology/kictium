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

#ifndef ALTIUM_SCHEMATIC_LINKS_H_
#define ALTIUM_SCHEMATIC_LINKS_H_

#include <io/altium/altium_design_links.h>

class SCHEMATIC;
class SCH_SHEET_PATH;


/// The ids of the sheet symbols and symbols of every sheet of a schematic
ALTIUM_UNIQUE_IDS AltiumSchematicIds( const SCHEMATIC& aSchematic );

/// "\SYMBOL\PART": the ids of the sheet symbols from the top down to the sheet, then that of the symbol on it
wxString AltiumPathOf( const SCH_SHEET_PATH& aSheet, const KIID& aSymbol, const ALTIUM_UNIQUE_IDS& aIds );

/**
 * The name Altium knows each part by, for every footprint path that can stand for it. A part of several units has the
 * id of its highest unit, below the sheet symbols of the sheet that holds its lowest.
 */
ALTIUM_BOARD_LINKS AltiumBoardLinks( const SCHEMATIC& aSchematic );

#endif // ALTIUM_SCHEMATIC_LINKS_H_

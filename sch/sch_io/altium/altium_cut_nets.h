/*
 * This program source code file is part of Kictium, a free EDA CAD application.
 *
 * Copyright (C) 2027 Jonny Reckless
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <vector>
#include <wx/string.h>

class ALTIUM_SHEET_LINKS;
class SCHEMATIC;
class SCH_SHEET_LIST;

/**
 * The nets of KiCad's which the drawing that is written does not join in Altium, each a line for the export's report.
 *
 * The drawing is what the screens hold and what \a aLinks adds, read by Altium's rules with the hierarchical scope:
 * wires and buses join by touching; on a sheet net labels and power objects join by name, ports by the net labels at
 * them, and buses give their members by name; sheet entries join the ports of their name on the sheet below, and
 * power objects join by name across sheets where no port is on their own wire.
 *
 * @param aHierarchy is the whole design's sheets, those of every top-level sheet.
 */
std::vector<wxString> AltiumCutNets( const SCH_SHEET_LIST& aHierarchy, const SCHEMATIC& aSchematic,
                                     const ALTIUM_SHEET_LINKS& aLinks );

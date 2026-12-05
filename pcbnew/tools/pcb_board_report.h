/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_BOARD_REPORT_H
#define PCB_BOARD_REPORT_H

#include <set>
#include <vector>

#include <wx/string.h>

#include <eda_units.h>

class BOARD;
class BOARD_ITEM;

/**
 * The Board Report behind Board Information (issue 302): the checklist's items, and the text each ticked one adds to
 * the report. It reads the board and says nothing else, so a test can ask for a report with no window.
 */

/// The checklist's items. Each is off until it is ticked.
enum class BOARD_REPORT_ITEM
{
    BOARD_SPECIFICATIONS,
    LAYER_INFORMATION,
    LAYER_PAIRS,
    COPPER_AREA,
    HOLE_AND_SLOT_SIZES,
    ANNULAR_RINGS,
    MASK_AND_PASTE_EXPANSIONS,
    RULE_VIOLATIONS,
    NET_LENGTHS,
    HOLE_TO_HOLE_DISTANCES,
    STACKUP_THICKNESSES
};

/// Every item, in the order the checklist and the report list them
const std::vector<BOARD_REPORT_ITEM>& AllBoardReportItems();

/// What the checklist calls an item
wxString BoardReportItemName( BOARD_REPORT_ITEM aItem );

struct BOARD_REPORT_OPTIONS
{
    std::set<BOARD_REPORT_ITEM> items;

    /// Report on the selected objects only. A selected footprint stands for its pads.
    bool                        isSelectedOnly = false;
    std::set<const BOARD_ITEM*> selection;

    EDA_UNITS units = EDA_UNITS::MM;
};

/// The smallest gap between two drilled holes: the distance between their edges, and which two they are
struct HOLE_SPACING
{
    int      holeCount = 0;
    bool     isFound = false; ///< false when there are fewer than two holes
    int      distance = 0;    ///< internal units, 0 when the holes touch
    wxString first;
    wxString second;
};

/**
 * The closest two drilled holes (pad holes and via holes) of the board, or of the selection against the board.
 * A sweep along X, so a board of thousands of holes is not a quadratic walk.
 */
HOLE_SPACING FindSmallestHoleSpacing( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions );

/// The report for the ticked items, one titled section each, in the checklist's order
wxString BuildBoardReport( const BOARD& aBoard, const BOARD_REPORT_OPTIONS& aOptions );

#endif // PCB_BOARD_REPORT_H

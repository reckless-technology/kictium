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

#pragma once

#include <vector>

#include <io/altium/altium_design_links.h>
#include <io/altium/altium_export_report.h>

class BOARD;
class FOOTPRINT;

/**
 * Write a board as Altium Designer documents in \a aDirectory: the board (.PcbDoc) and a .PcbLib of the footprints it
 * uses, named \a aProjectName, and list both in the project file (.PrjPcb) of that name, which is made if it is not
 * there.
 *
 * @param aLinks names the part of the schematic that each footprint is, none where the board has no schematic.
 * @throw IO_ERROR if a file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportBoardToAltium( BOARD& aBoard, const wxString& aDirectory, const wxString& aProjectName,
                                          const ALTIUM_BOARD_LINKS& aLinks );

/**
 * Write \a aFootprints as an Altium PCB library at \a aFilePath.
 *
 * @throw IO_ERROR if the file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportFootprintsToAltium( const std::vector<const FOOTPRINT*>& aFootprints,
                                               const wxString&                      aFilePath );

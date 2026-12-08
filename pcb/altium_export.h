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

#pragma once

#include <vector>

#include <io/altium/altium_export_report.h>

class BOARD;
class FOOTPRINT;

/**
 * Write a board as Altium Designer documents in \a aDirectory: the board (.PcbDoc) and a .PcbLib of the footprints it
 * uses, named \a aProjectName, and list both in the project file (.PrjPcb) of that name, which is made if it is not
 * there.
 *
 * @throw IO_ERROR if a file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportBoardToAltium( BOARD& aBoard, const wxString& aDirectory, const wxString& aProjectName );

/**
 * Write \a aFootprints as an Altium PCB library at \a aFilePath.
 *
 * @throw IO_ERROR if the file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportFootprintsToAltium( const std::vector<const FOOTPRINT*>& aFootprints,
                                               const wxString&                      aFilePath );

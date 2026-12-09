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

#include <io/altium/altium_export_report.h>

class LIB_SYMBOL;
class SCHEMATIC;

/**
 * Write a schematic as an Altium Designer project in \a aDirectory: the project (.PrjPcb), a .SchDoc for each sheet
 * and a .SchLib of the symbols the sheets use, all named \a aProjectName. A project file already there keeps the
 * board documents it lists.
 *
 * @throw IO_ERROR if a file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportSchematicToAltium( SCHEMATIC& aSchematic, const wxString& aDirectory,
                                              const wxString& aProjectName );

/**
 * Write \a aSymbols as an Altium schematic library at \a aFilePath.
 *
 * @throw IO_ERROR if the file cannot be written.
 */
ALTIUM_EXPORT_REPORT ExportSymbolsToAltium( const std::vector<const LIB_SYMBOL*>& aSymbols, const wxString& aFilePath );

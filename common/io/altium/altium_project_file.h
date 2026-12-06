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

#include <map>
#include <string>
#include <vector>

#include <wx/string.h>

#include <widgets/report_severity.h>


/**
 * The Altium project file (.PrjPcb) Kictium writes: an INI text that lists the documents of a design, which
 * Altium Designer and Kictium's own importer both read.
 *
 * The schematic and the board are written by different parts of the program, so each adds its documents to the
 * file the other may already have made.
 */
class ALTIUM_PROJECT_FILE
{
public:
    /// The level of each electrical rule the project sets, by the number Altium gives the rule (Type<n>): 0 reports
    /// nothing, 1 a warning, 2 an error. A rule not listed keeps Altium's own default level.
    using ERC_LEVELS = std::map<int, int>;

    /// The number of Altium's "unconnected pin" rule, which KiCad's "pin not connected" is
    static constexpr int ERC_UNCONNECTED_PIN = 69;

    /// The level Altium gives a violation that KiCad reports at \a aSeverity: 2 for an error, 1 for a warning, 0 for
    /// an ignored rule. Anything else KiCad reports is an error as far as Altium is concerned.
    static int ErcLevelOf( SEVERITY aSeverity );

    /// A project that lists \a aDocuments, the names of the documents beside it (relative paths).
    static std::string Text( const std::vector<wxString>& aDocuments, const ERC_LEVELS& aLevels = ERC_LEVELS() );

    /// The documents a project file lists, as written in it; empty if the file does not exist.
    static std::vector<wxString> ReadDocuments( const wxString& aProjectPath );

    /**
     * Add \a aDocuments to the project at \a aProjectPath, which is made if it does not exist. A document already
     * listed (by name, ignoring case) is not listed twice.
     *
     * @throw IO_ERROR if the file cannot be written.
     */
    static void AddDocuments( const wxString& aProjectPath, const std::vector<wxString>& aDocuments,
                              const ERC_LEVELS& aLevels = ERC_LEVELS() );

    /// A stable eight-letter identifier made from \a aSeed, in the form Altium gives its unique identifiers.
    static std::string UniqueId( const std::string& aSeed );
};

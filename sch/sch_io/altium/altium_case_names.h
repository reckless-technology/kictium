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


#ifndef ALTIUM_CASE_NAMES_H_
#define ALTIUM_CASE_NAMES_H_

#include <map>
#include <memory>
#include <vector>
#include <wx/string.h>

class BUS_ALIAS;
class EDA_TEXT;
class SCHEMATIC;


/**
 * Altium ignores case in net names, so nets of KiCad's whose names differ in case alone would be one net in an Altium
 * project wherever their names meet there: power objects and global labels across the design, and labels, ports and
 * sheet entries on a sheet.  For as long as this object lives, all but one of such nets have "_2", "_3" and so on after
 * their names in the schematic; then the design is as it was.
 *
 * The net of a power object keeps its name before that of a port, which keeps it before that of a global label, and
 * that before that of a net label.
 */
class ALTIUM_CASE_NAMES
{
public:
    /// Rename what meets in \a aSchematic, whose connectivity is calculated first
    explicit ALTIUM_CASE_NAMES( SCHEMATIC& aSchematic );

    ALTIUM_CASE_NAMES( const ALTIUM_CASE_NAMES& ) = delete;
    ALTIUM_CASE_NAMES& operator=( const ALTIUM_CASE_NAMES& ) = delete;

    /// The name of each net which has another for the export, by KiCad's name of it: both as a board saves them
    const std::map<wxString, wxString>& NetNames() const { return m_netNames; }

    /// A line for the export's report for each net in NetNames()
    const std::vector<wxString>& Report() const { return m_report; }

    /**
     * The renaming must leave the design's pins divided into nets as they were.  A line for the report for each net of
     * which that is not so, given each pin's net before and after.
     */
    static std::vector<wxString> DividedOtherwise( const std::vector<std::pair<wxString, wxString>>& aPins );

private:
    /**
     * What was changed in the design, which is put back when this goes.  The design may be the one a user has open, so
     * this is a member, made before the first change: it goes where the constructor throws too.
     */
    struct CHANGES
    {
        explicit CHANGES( SCHEMATIC& aSchematic ) :
                m_schematic( aSchematic )
        {
        }

        ~CHANGES();

        SCHEMATIC&                                  m_schematic;
        std::vector<std::pair<EDA_TEXT*, wxString>> m_texts; ///< what each renamed text was

        /// each changed bus alias with the members it had
        std::vector<std::pair<std::shared_ptr<BUS_ALIAS>, std::vector<wxString>>> m_aliases;
    };

    CHANGES                      m_changes;
    std::map<wxString, wxString> m_netNames;
    std::vector<wxString>        m_report;
};

#endif // ALTIUM_CASE_NAMES_H_

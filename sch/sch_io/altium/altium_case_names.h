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
#include <vector>
#include <wx/string.h>

class EDA_TEXT;
class SCHEMATIC;


/**
 * Altium ignores case in net names, so nets of KiCad's whose names differ in case alone would be one net in an Altium
 * project wherever their names meet there: power objects and global labels across the design, and labels, ports and
 * sheet entries on a sheet.  For as long as this object lives, all but one of such nets have "_2", "_3" and so on after
 * their names in the schematic; then the design is as it was.  A net which is a member of a bus is never renamed, and
 * nothing is where the renaming would change which pins are on which net: the report then names the nets Altium joins.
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

    /// A line for the export's report for each net in NetNames(), and for each two which stay one in Altium
    const std::vector<wxString>& Report() const { return m_report; }

    /// Whether the pins, each given with its net before and after, are divided into nets otherwise than they were
    static bool IsDividedOtherwise( const std::vector<std::pair<wxString, wxString>>& aPins );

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

        /// Put the design back as it was
        void Restore();

        SCHEMATIC&                                  m_schematic;
        std::vector<std::pair<EDA_TEXT*, wxString>> m_texts; ///< what each renamed text was
    };

    CHANGES                      m_changes;
    std::map<wxString, wxString> m_netNames;
    std::vector<wxString>        m_report;
};

#endif // ALTIUM_CASE_NAMES_H_

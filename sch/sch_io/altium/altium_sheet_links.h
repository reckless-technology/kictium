/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2026 KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
 * later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program. If not, see
 * <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <map>
#include <memory>
#include <utility>
#include <vector>
#include <wx/string.h>

class SCH_ITEM;
class SCH_SCREEN;
class SCH_SHEET;
class SCH_SHEET_LIST;

/**
 * The sheet entries and ports a hierarchical design needs in Altium, where a global label or a power net crosses
 * sheets without them. A global label is written as a port, which Altium joins to nothing but a sheet entry of its
 * name; and a port on the net of a power object makes the object local to its sheet. Both are joined by an entry of
 * the name on each sheet symbol up to the sheet they share, each with a short wire or bus and a net label of the name.
 *
 * The drawing items are for the writer alone: they are on no screen and no sheet symbol, and the design is left as it
 * was.
 */
class ALTIUM_SHEET_LINKS
{
public:
    /**
     * @param aHierarchy is the design's sheets.
     */
    explicit ALTIUM_SHEET_LINKS( const SCH_SHEET_LIST& aHierarchy );

    ~ALTIUM_SHEET_LINKS();

    ALTIUM_SHEET_LINKS( const ALTIUM_SHEET_LINKS& ) = delete;
    ALTIUM_SHEET_LINKS& operator=( const ALTIUM_SHEET_LINKS& ) = delete;

    /// What is to be written on a sheet besides what its screen holds
    std::vector<SCH_ITEM*> AddedTo( const SCH_SCREEN& aScreen ) const;

    /// What could not be joined, each a line for the export's report
    const std::vector<wxString>& NotKept() const { return m_notKept; }

private:
    void add( const SCH_SCREEN& aScreen, std::unique_ptr<SCH_ITEM> aItem );

    std::vector<std::unique_ptr<SCH_ITEM>>              m_items;
    std::map<const SCH_SCREEN*, std::vector<SCH_ITEM*>> m_added;
    std::vector<wxString>                               m_notKept;
};

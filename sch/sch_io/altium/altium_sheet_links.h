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
#include <set>
#include <utility>
#include <vector>
#include <wx/string.h>

class SCH_ITEM;
class SCH_SCREEN;
class SCH_SHEET;
class SCH_SHEET_LIST;

/**
 * What is drawn for the Altium files alone, so that Altium joins what KiCad joins.
 *
 * A net label goes on each side of a jumper inside a part. The rest is for a design of several sheets, whose project is
 * written with the hierarchical net scope: labels and ports stay on their sheet, only sheet entries cross, and power
 * objects are joined by name unless a port is on their own wire. A global label across sheets is written as a port and
 * joined by an entry of its name on each sheet symbol up to the sheet they share, each with a short wire or bus and a
 * net label of the name; beside a power object of the name a net label and a power object are enough. A port on its own
 * wire makes local what is local in KiCad: a local power object, and a name with a variable that reads differently from
 * sheet to sheet.
 *
 * Where a sheet symbol has no room for an entry, or a name is on several top-level sheets, every sheet of the name has
 * a net label and a power object instead, which joins by name. The report names every net that is left cut.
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

    /// What of a sheet's screen is drawn otherwise among what is added, and so not written
    std::set<const SCH_ITEM*> LeftOutOf( const SCH_SCREEN& aScreen ) const;

    /// The global labels which are written as net labels: their sheets are joined by other means, or by none
    const std::set<const SCH_ITEM*>& NetLabels() const { return m_netLabels; }

    /// What could not be joined, each a line for the export's report
    const std::vector<wxString>& NotKept() const { return m_notKept; }

private:
    void add( const SCH_SCREEN& aScreen, std::unique_ptr<SCH_ITEM> aItem );

    /// Net labels on the wires of the pins a part joins inside itself, which Altium does not
    void joinJumpers( const SCH_SHEET_LIST& aHierarchy );

    /**
     * A sheet entry with a range on a bus which is written as a signal harness gets a bus of its own, which Altium
     * asks for: "Bus Sheet Entry placed on a harness" leaves it unconnected. Each member's wire has the label of its
     * net and that of the member of the added bus.
     * Altium names a net after a member of a labeled bus rather than after a wire's label, and after the one of two
     * that sorts first: the nets' own names get labeled buses, and the added bus a name that sorts after them.
     */
    void giveRangedEntriesBuses( const SCH_SHEET_LIST& aHierarchy );

    /// Adds to the report each net of KiCad's that what is drawn leaves cut in Altium
    void reportCutNets( const SCH_SHEET_LIST& aHierarchy );

    std::vector<std::unique_ptr<SCH_ITEM>>                 m_items;
    std::map<const SCH_SCREEN*, std::vector<SCH_ITEM*>>    m_added;
    std::map<const SCH_SCREEN*, std::set<const SCH_ITEM*>> m_leftOut;
    std::set<const SCH_ITEM*>                              m_netLabels;
    std::vector<wxString>                                  m_notKept;
};

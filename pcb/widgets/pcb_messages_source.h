/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_MESSAGES_SOURCE_H
#define PCB_MESSAGES_SOURCE_H

#include <functional>
#include <map>
#include <vector>

#include <eda_units.h>
#include <kiid.h>
#include <wx/datetime.h>
#include <wx/string.h>

#include <widgets/messages_pane.h>

class BOARD;
class PCB_EDIT_FRAME;


/**
 * Fills the Messages panel with the board's DRC violations.
 *
 * One row per marker that carries a DRC record (excluded markers are left out), sorted by class and message text (the checker reports in no fixed order), worded
 * by DRC_VIOLATION_TEXT. A double-click on a row makes the board show the violation: the layer of the violation is
 * made visible and active, the offending objects are selected and the view zooms in on them.
 */
class PCB_MESSAGES_SOURCE
{
public:
    PCB_MESSAGES_SOURCE( PCB_EDIT_FRAME* aFrame, MESSAGES_PANE* aPane );

    /// Rebuild the pane's rows from the board's markers now
    void Refresh();

    /// Rebuild the rows once, after the current event is handled; many calls make one rebuild
    void ScheduleRefresh();

    /// Select the objects of the violation of marker \a aMarkerId and zoom in on them
    void ShowViolation( const KIID& aMarkerId );

    /**
     * The rows for \a aBoard's violations.
     *
     * \a aFirstSeen holds the time each marker was first listed; a marker not in it is entered with \a aNow.
     * \a aActivate, when given, is what a row's double-click calls with its marker's id.
     */
    static std::vector<MESSAGES_ROW> BuildRows( BOARD& aBoard, EDA_UNITS aUnits, std::map<KIID, wxDateTime>& aFirstSeen,
                                                const wxDateTime&                         aNow,
                                                const std::function<void( const KIID& )>& aActivate = {} );

private:
    PCB_EDIT_FRAME*            m_frame;
    MESSAGES_PANE*             m_pane;
    std::map<KIID, wxDateTime> m_firstSeen;
    bool                       m_refreshPending = false;
};

#endif // PCB_MESSAGES_SOURCE_H

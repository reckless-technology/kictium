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
#ifndef LIBRARY_PANEL_PARTS_H
#define LIBRARY_PANEL_PARTS_H

#include <functional>

#include <wx/string.h>

class wxBoxSizer;
class wxListCtrl;
class wxWindow;

/**
 * The parts the SCH Library panel (sch/widgets/panel_sch_library.h) and the PCB Library panel
 * (pcb/widgets/panel_pcb_library.h) share: the Place, Add, Delete and Edit row, choosing a row of the list, and what a
 * follow of the editor does (#865). Their masks, sorting and other lists stay their own.
 */

/// What a library panel does to follow the editor's target library and item.
enum class LIBRARY_FOLLOW_STEP
{
    SWITCH_LIBRARY, ///< the target is in another library: list that one, with the target chosen
    SELECT_ITEM,    ///< the target is another item of the library shown: choose it
    NONE            ///< the panel already shows the target, or the editor targets only a library
};

LIBRARY_FOLLOW_STEP LibraryFollowStep( const wxString& aShownLibrary, const wxString& aChosenItem,
                                       const wxString& aTargetLibrary, const wxString& aTargetItem );

/// A button of the Place, Add, Delete and Edit row.
struct LIBRARY_ACTION
{
    wxString              toolTip;
    std::function<void()> run;       ///< on a click
    std::function<bool()> isEnabled; ///< read at each UpdateUI
};

/// The row's buttons; each is named the prefix and its label ("SchLibrary" gives "SchLibraryPlace" and so on).
struct LIBRARY_ACTIONS
{
    wxString       namePrefix;
    LIBRARY_ACTION placeAction;
    LIBRARY_ACTION addAction;
    LIBRARY_ACTION deleteAction;
    LIBRARY_ACTION editAction;
};

/**
 * The Place, Add, Delete and Edit buttons in \a aParent, side by side in equal widths 4 pixels apart, each enabled from
 * UpdateUI by its own test. The caller adds the returned row to its sizer.
 */
wxBoxSizer* BuildLibraryActionButtons( wxWindow* aParent, const LIBRARY_ACTIONS& aActions );

/// Select and focus the row \a aIndex of \a aList, and scroll it into view.
void SelectListRow( wxListCtrl* aList, long aIndex );

/// Clear every selected row of \a aList.
void ClearListSelection( wxListCtrl* aList );

#endif // LIBRARY_PANEL_PARTS_H

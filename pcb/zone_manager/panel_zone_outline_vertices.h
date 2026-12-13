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

#include <functional>

#include <wx/panel.h>

class PCB_BASE_FRAME;
class STD_BITMAP_BUTTON;
class WX_GRID;
class ZONE;
class wxGridEvent;


/**
 * The Polygon Pour Manager's Outline Vertices table (#298): a row per corner of the selected pour's outlines and holes,
 * with X, Y and Arc Angle, and Add and Delete under it. X and Y are edited in place, in the user's units and from the
 * user origin; Add puts a corner halfway along the edge after the selected one, and Delete removes the selected corner
 * where three or more stay. A pour's outline has straight edges, so Arc Angle is always 0 and read only. The edits are
 * made on the dialog's copy of the pour and land with OK.
 */
class PANEL_ZONE_OUTLINE_VERTICES : public wxPanel
{
public:
    PANEL_ZONE_OUTLINE_VERTICES( wxWindow* aParent, PCB_BASE_FRAME* aFrame );

    /// Show the corners of \a aZone, or none for null
    void SetZone( ZONE* aZone );

    /// Called after each edit of the shown pour's outline, with the pour
    void SetOnChanged( std::function<void( ZONE* )> aOnChanged ) { m_onChanged = std::move( aOnChanged ); }

private:
    void fillRows();
    void onCellChanged( wxGridEvent& aEvent );
    void onAdd();
    void onDelete();

    /// The row the cursor is on, or -1
    int selectedRow() const;

    /// Tell the dialog, fill the rows again and keep the cursor on \a aRow
    void changed( int aRow );

    PCB_BASE_FRAME*              m_frame;
    ZONE*                        m_zone = nullptr;
    WX_GRID*                     m_grid;
    STD_BITMAP_BUTTON*           m_addButton;
    STD_BITMAP_BUTTON*           m_deleteButton;
    std::function<void( ZONE* )> m_onChanged;
};

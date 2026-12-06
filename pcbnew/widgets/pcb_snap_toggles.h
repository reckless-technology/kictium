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


#ifndef PCB_SNAP_TOGGLES_H
#define PCB_SNAP_TOGGLES_H

#include <vector>

#include <settings/snap_settings.h>

#include <wx/string.h>

class wxWindow;

/**
 * @file pcb_snap_toggles.h
 * The snap toggles `Ctrl+E` offers while a part moves, in the order the panel lists them: the grid, guides and axes,
 * then what the cursor snaps to. The ones KiCad's snapping has an equivalent for are switches on its own settings; the
 * rest are listed disabled, with the reason.
 */

enum class SNAP_TOGGLE_ID
{
    GRIDS,
    GUIDES,
    AXES,
    TRACK_VERTICES,
    TRACK_LINES,
    ARC_CENTERS,
    INTERSECTIONS,
    PAD_CENTERS,
    PAD_VERTICES,
    PAD_EDGES,
    VIA_CENTERS,
    TEXTS,
    REGIONS,
    BOARD_SHAPE,
    FOOTPRINT_ORIGINS,
    BODY_SNAP_POINTS_3D
};

struct SNAP_TOGGLE
{
    SNAP_TOGGLE_ID m_id;
    wxString       m_label;
    bool           m_isOnByDefault;     ///< Altium's default, which a toggle KiCad has no setting for shows
    bool           m_isSupported;       ///< KiCad has a setting this one switches
    wxString       m_unsupportedReason; ///< what the disabled entry's tooltip says, when it is not supported
};

/// Every toggle, in the panel's order
const std::vector<SNAP_TOGGLE>& SnapToggles();

/// What the toggles read and write of KiCad's snapping
struct SNAP_TOGGLE_SETTINGS
{
    bool              m_isGridSnapping = true;
    bool              m_isAxisAlignment = false; ///< Axes: the pick point lines up with other objects' hotspots
    MAGNETIC_SETTINGS m_magnetic;
};

/// Whether a supported toggle is on; an unsupported one reads off
bool IsSnapToggleOn( SNAP_TOGGLE_ID aId, const SNAP_TOGGLE_SETTINGS& aSettings );

/// Turn a supported toggle on or off; an unsupported one changes nothing. Returns whether anything was supported.
bool SetSnapToggle( SNAP_TOGGLE_ID aId, bool aIsOn, SNAP_TOGGLE_SETTINGS& aSettings );

/**
 * Show the toggles in a small panel at the pointer. Each switch is made as it is clicked; the panel closes on Esc
 * (or a click away), and nothing else happens while it is open, which is modal.
 *
 * @param aSettings read on opening and updated as the toggles are clicked.
 */
void ShowSnapTogglePanel( wxWindow* aParent, SNAP_TOGGLE_SETTINGS& aSettings );

#endif // PCB_SNAP_TOGGLES_H

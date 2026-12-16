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
#ifndef DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS_H
#define DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS_H

#include <vector>

#include <dialog_shim.h>
#include <layer_ids.h>

#include "footprint_library_diff.h"

class PCB_BASE_FRAME;
class wxDataViewListCtrl;

/**
 * Update From PCB Libraries - Options (Altium's first step of T L): the layers the comparison includes, the board's
 * layers then Pad Holes and Via Holes, each with its color and an Include box, with Include All and its menu. OK goes on
 * to the comparison; Update All Footprints updates every component without it (wxID_YES).
 */
class DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS : public DIALOG_SHIM
{
public:
    DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS( PCB_BASE_FRAME* aFrame );

    /// The layers ticked.
    FOOTPRINT_DIFF_LAYERS GetLayers() const;

    /// Tick or untick every row, or only the rows chosen in the list (the Include All menu's entries).
    void SetIncluded( bool aIsIncluded, bool aIsOnlySelected );

protected:
    /// Return in the layer list is OK, as in Altium; the list would otherwise take it to activate its row.
    void OnCharHook( wxKeyEvent& aEvent ) override;

private:
    bool isIncluded( int aRow ) const;

    wxDataViewListCtrl*       m_layerList;
    std::vector<PCB_LAYER_ID> m_layers; ///< the layer of each board row, in the list's order
    int                       m_padHolesRow;
    int                       m_viaHolesRow;
};

#endif // DIALOG_UPDATE_FROM_PCB_LIBRARIES_OPTIONS_H

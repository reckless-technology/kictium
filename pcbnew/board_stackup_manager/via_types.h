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

#include <vector>

#include <wx/string.h>

#include <layer_ids.h>
#include <pcb_track_types.h>

class BOARD;


/// One via type of the Layer Stack Manager's Via Types tab: a span of copper layers a via can have
struct VIA_TYPE_ROW
{
    wxString     m_name; ///< "Thru 1:4", "Blind 1:3", "Buried 2:3"
    VIATYPE      m_type = VIATYPE::THROUGH;
    int          m_firstPosition = 1; ///< position of the first and last copper layer in the stack, from 1
    int          m_lastPosition = 2;
    PCB_LAYER_ID m_firstLayer = F_Cu;
    PCB_LAYER_ID m_lastLayer = B_Cu;
    bool         m_microvia = false; ///< a microvia can have this span: an outer layer to its neighbor
    wxString     m_mirrorName;       ///< the type on the other side of the board, empty when it is its own mirror
};


/**
 * The via types a board of these copper layers can have. KiCad keeps no list of them in the stackup or in the design
 * rules: each via carries its own first and last layer, and any pair of copper layers is allowed, so the list is
 * derived from the layer count: a through via, a blind via from either outer layer to each inner layer, and a buried
 * via between each pair of inner layers. A span between an outer layer and its neighbor can also be a microvia.
 *
 * @param aCopperLayers is the copper stack, top first. Fewer than two gives nothing.
 */
std::vector<VIA_TYPE_ROW> BuildViaTypes( const std::vector<PCB_LAYER_ID>& aCopperLayers );

/// The copper layers of a board of a count, top first: F.Cu, the inner layers, B.Cu
std::vector<PCB_LAYER_ID> CopperStackOf( int aCopperLayerCount );

/// How many vias of the board span exactly these two copper layers
int CountViasOnSpan( const BOARD& aBoard, PCB_LAYER_ID aFirst, PCB_LAYER_ID aLast );

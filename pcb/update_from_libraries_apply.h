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
#ifndef UPDATE_FROM_LIBRARIES_APPLY_H
#define UPDATE_FROM_LIBRARIES_APPLY_H

#include <layer_ids.h>

class BOARD;
class BOARD_COMMIT;
class FOOTPRINT;
enum class FLIP_DIRECTION;

/**
 * What an update from the library replaces: Altium's Component(s) Update Options, "Primitives / Attributes to Update".
 * Pads always come from the library. What is not ticked stays as the board has it.
 */
struct FOOTPRINT_UPDATE_OPTIONS
{
    bool m_isTextUpdated = true;                ///< Text: On Any Layer (content, layer and style; never position)
    bool m_isSilkscreenUpdated = true;          ///< Other: On SilkScreen Layers
    bool m_isMechanicalUpdated = true;          ///< Other: On Mechanical Layers
    bool m_isOtherLayersUpdated = true;         ///< Other: On Other Layers
    bool m_isSolderMaskExpansionUpdated = true; ///< Pad(s) Attributes: Solder Mask Expansion
    bool m_isPasteMaskExpansionUpdated = true;  ///< Pad(s) Attributes: Paste Mask Expansion
    bool m_isThermalReliefUpdated = true;       ///< Pad(s) Attributes: Thermal Relief Overrides
};

/// Which of the update options' graphic rows a layer belongs to.
enum class UPDATE_LAYER_CLASS
{
    SILKSCREEN, ///< the silkscreens
    MECHANICAL, ///< fabrication, courtyards, the user and drawing layers, the margin
    OTHER       ///< copper, masks, paste, adhesive and the board edge
};

UPDATE_LAYER_CLASS ClassifyUpdateLayer( PCB_LAYER_ID aLayer );

/**
 * Put aFresh, the footprint read from the library, on the board in place of aExisting, in aCommit. Graphics of a class
 * not ticked are the board's own, carried over; pad expansions and thermal overrides not ticked are the board's pads'.
 * Texts keep their positions whatever the options, as Altium keeps a moved designator.
 */
void UpdateFootprintFromLibrary( BOARD& aBoard, FOOTPRINT* aExisting, FOOTPRINT* aFresh, BOARD_COMMIT& aCommit,
                                 FLIP_DIRECTION aFlipDirection, const FOOTPRINT_UPDATE_OPTIONS& aOptions );

#endif // UPDATE_FROM_LIBRARIES_APPLY_H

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

#ifndef OUTSET_SESSION_VALUES_H
#define OUTSET_SESSION_VALUES_H

#include <base_units.h>
#include <board.h>
#include <board_design_settings.h>
#include <layer_ids.h>
#include <tools/board_session_mark.h>
#include <tools/item_modification_routine.h>

#include <optional>

/**
 * The Outset dialog's parameters, remembered from one outset to the next on one board and back to their defaults
 * when a board not seen before is loaded (#833, the rule of #831).
 *
 * Each editor frame has its own CONVERT_TOOL and so its own set: the footprint editor's defaults suit a courtyard,
 * the board editor's a slot cut in the board edge. The line width is the board's own for the layer, read when the
 * values reset, so it follows each board rather than the first one opened.
 */
class OUTSET_SESSION_VALUES
{
public:
    static constexpr int          FOOTPRINT_OUTSET_DISTANCE = pcbIUScale.mmToIU( 0.25 ); ///< A common courtyard outset
    static constexpr int          FOOTPRINT_GRID_ROUNDING = pcbIUScale.mmToIU( 0.01 );
    static constexpr PCB_LAYER_ID FOOTPRINT_LAYER = F_CrtYd;

    static constexpr int          BOARD_OUTSET_DISTANCE = pcbIUScale.mmToIU( 1 );
    static constexpr PCB_LAYER_ID BOARD_LAYER = Edge_Cuts; ///< Outsets are often slots

    /// The parameters a first outset on \a aBoard is offered, in the footprint editor or the board editor
    static OUTSET_ROUTINE::PARAMETERS Defaults( bool aIsFootprintEditor, const BOARD& aBoard )
    {
        const BOARD_DESIGN_SETTINGS& settings = aBoard.GetDesignSettings();

        if( aIsFootprintEditor )
        {
            return OUTSET_ROUTINE::PARAMETERS{
                FOOTPRINT_OUTSET_DISTANCE,
                false, // roundCorners
                false, // useSourceLayers
                true,  // useSourceWidths
                FOOTPRINT_LAYER,
                settings.GetLineThickness( FOOTPRINT_LAYER ),
                FOOTPRINT_GRID_ROUNDING,
                false, // deleteSourceItems
            };
        }

        return OUTSET_ROUTINE::PARAMETERS{
            BOARD_OUTSET_DISTANCE,
            true, // roundCorners
            true, // useSourceLayers
            true, // useSourceWidths
            BOARD_LAYER,
            settings.GetLineThickness( BOARD_LAYER ),
            std::nullopt, // gridRounding
            false,        // deleteSourceItems
        };
    }

    /// The parameters back to \a aBoard's defaults when it is a board not seen before (BOARD_SESSION_MARK)
    void FollowBoard( const BOARD* aBoard, bool aIsFootprintEditor )
    {
        if( m_board.TakeIsNewBoard( aBoard ) )
            parameters = Defaults( aIsFootprintEditor, *aBoard );
    }

    /// What the Outset dialog shows and the outset uses; meaningful once FollowBoard has seen a board
    OUTSET_ROUTINE::PARAMETERS parameters{};

private:
    BOARD_SESSION_MARK m_board;
};

#endif // OUTSET_SESSION_VALUES_H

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

#ifndef PCB_SELECT_SCOPES_H
#define PCB_SELECT_SCOPES_H

#include <vector>

#include <layer_ids.h>
#include <math/box2.h>
#include <math/vector2d.h>

class BOARD;
class BOARD_ITEM;
class PAD;
class SHAPE_LINE_CHAIN;


/**
 * @file pcb_select_scopes.h
 * What Edit > Select and Edit > DeSelect pick by rule rather than by pointing: everything on a layer, the free
 * objects, the locked ones, the pads off the grid, whatever lies outside an area. Nothing here selects anything or
 * looks at the display, so a test can run each rule on a constructed board; the selection tool takes the items and
 * applies its own filter and visibility to them.
 */

/// The kinds of Select and DeSelect command, one per entry of the two submenus
enum class SELECT_SCOPE
{
    LASSO,              ///< inside a freehand outline
    INSIDE_AREA,        ///< wholly inside a rectangle
    OUTSIDE_AREA,       ///< wholly outside a rectangle
    TOUCHING_RECTANGLE, ///< touched by a rectangle
    TOUCHING_LINE,      ///< touched by a line
    ALL_ON_LAYER,       ///< everything on the active layer
    FREE_OBJECTS,       ///< objects that belong to no footprint
    ALL_LOCKED,         ///< locked objects
    OFF_GRID_PADS,      ///< pads whose centers are not on the grid
    TOGGLE,             ///< every selectable object, selected or not, the other way round
    CONNECTED_COPPER    ///< the copper connected to each object that is picked
};

namespace PCB_SELECT_SCOPES
{
/**
 * Everything on \a aLayer: tracks, vias, zones and drawings on it, a footprint that sits on it and, for a footprint
 * that does not, its pads, text and graphics that do (a through-hole pad of a bottom-side part is on the top copper).
 */
std::vector<BOARD_ITEM*> ItemsOnLayer( const BOARD& aBoard, PCB_LAYER_ID aLayer );

/// The objects that belong to no footprint: tracks, vias, zones and drawings, never a footprint or what is in one.
std::vector<BOARD_ITEM*> FreeItems( const BOARD& aBoard );

/// The locked objects: a locked footprint counts once, and an object of an unlocked footprint when it is locked itself.
std::vector<BOARD_ITEM*> LockedItems( const BOARD& aBoard );

/**
 * The pads whose centers are further than one internal unit from a point of the grid.
 *
 * @param aGrid the grid's spacing in x and y; a spacing of zero in an axis leaves that axis alone.
 * @param aOrigin the grid's origin.
 */
std::vector<PAD*> OffGridPads( const BOARD& aBoard, const VECTOR2D& aGrid, const VECTOR2D& aOrigin );

/// The footprints, tracks, vias, zones and drawings that no part of touches \a aArea (what lies wholly outside it).
std::vector<BOARD_ITEM*> ItemsOutsideArea( const BOARD& aBoard, const BOX2I& aArea );

/// The thin outline of a line from \a aStart to \a aEnd, that an object touching the line touches (a few units wide).
SHAPE_LINE_CHAIN LineOutline( const VECTOR2I& aStart, const VECTOR2I& aEnd );
} // namespace PCB_SELECT_SCOPES

#endif // PCB_SELECT_SCOPES_H

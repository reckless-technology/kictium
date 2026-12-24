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

#ifndef PNS_CONFLICT_MODE_H
#define PNS_CONFLICT_MODE_H

#include <array>

#include <math/vector2d.h>

namespace PNS
{
class ITEM;
class ROUTER;
class ROUTING_SETTINGS;

/**
 * What the router does about what is in its way, as Shift+R steps through it (Altium's conflict resolution modes,
 * docs/reckless/interactive-routing.md R1). Kictium's settings hold each as a router mode and the "allow DRC
 * violations" flag, which matters only to highlighting collisions.
 */
enum class CONFLICT_MODE
{
    IGNORE_OBSTACLES, ///< Highlight collisions, violations allowed: the route goes to the cursor and is put down there
    WALK_AROUND,      ///< Walk around
    SHOVE,            ///< Shove (Altium's Push, and its Hug and Push, which Shove with the optimizer on already does)
    STOP              ///< Highlight collisions, violations refused: the route shows them and a click does not fix it
};

/**
 * The order Shift+R steps through: the order Altium's documentation lists the modes in, Hug and Push being Shove's and
 * its autoroute modes left out. The order on Altium's own screen has not been seen; this table is the one place it is
 * written, so a different order costs one edit.
 */
constexpr std::array<CONFLICT_MODE, 4> CONFLICT_MODE_CYCLE = { CONFLICT_MODE::IGNORE_OBSTACLES,
                                                               CONFLICT_MODE::WALK_AROUND, CONFLICT_MODE::SHOVE,
                                                               CONFLICT_MODE::STOP };

/// The conflict mode the settings are in
CONFLICT_MODE ConflictModeOf( const ROUTING_SETTINGS& aSettings );

/**
 * Store a conflict mode: its router mode, and for the two that highlight collisions whether violations are allowed.
 * Walk around and Shove leave the flag as it is, since it means nothing to them.
 */
void SetConflictMode( ROUTING_SETTINGS& aSettings, CONFLICT_MODE aMode );

/// The mode after @a aMode in the cycle, and the first after the last
CONFLICT_MODE NextConflictMode( CONFLICT_MODE aMode );

/**
 * Shift+R: store the next conflict mode, and place a route in hand again for the cursor where it is, so the picture
 * follows the key without a mouse move.
 *
 * @param aCursor where the cursor is: the point the route was last placed for.
 * @param aEndItem the item the route was last placed onto, if any.
 * @return the mode now stored.
 */
CONFLICT_MODE CycleConflictMode( ROUTER& aRouter, const VECTOR2I& aCursor, ITEM* aEndItem );

} // namespace PNS

#endif // PNS_CONFLICT_MODE_H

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

#ifndef PNS_PAIR_RELAY_H
#define PNS_PAIR_RELAY_H

#include <optional>

#include <geometry/shape_line_chain.h>

namespace PNS
{

/// A differential pair's two member lines, laid again by RelayPair
struct RELAID_PAIR
{
    SHAPE_LINE_CHAIN p; ///< the positive member
    SHAPE_LINE_CHAIN n; ///< the negative member
};


/**
 * How far apart a differential pair's members run, center to center, where they are coupled: the least distance between
 * a segment of one and a parallel segment of the other beside it.  Where the members leave the pair for their pads they
 * are farther apart, so the least is the coupled pitch.
 *
 * @param aP the positive member's centerline
 * @param aN the negative member's centerline
 * @return the pitch, or nothing when no segment of one runs beside a parallel segment of the other
 */
std::optional<int> PairPitch( const SHAPE_LINE_CHAIN& aP, const SHAPE_LINE_CHAIN& aN );


/**
 * Lay a differential pair's members again at a new pitch (Retrace Selected, #1094).
 *
 * Where the members run coupled, about @a aOldPitch apart center to center, each coupled segment moves away from its
 * partner, or toward it, by half the change to @a aNewPitch. The pair's center line stays where it was, and the
 * coupling holds through every corner, because a corner's new point is where its two moved segments meet.
 *
 * A segment that is not coupled, such as where a member leaves the pair for its pad, keeps its line: its ends slide
 * along that line to meet the moved neighbors.  A member's first or last segment that is itself coupled keeps its end,
 * which is on a pad or a via, and reaches its moved line through a 45-degree jog at that end.
 *
 * Arcs are not handled: the members must be straight segments only.
 *
 * @param aP the positive member's centerline
 * @param aN the negative member's centerline
 * @param aOldPitch the members' distance apart, center to center, where they are coupled now: a segment pair within a
 *                  tenth of it is taken as coupled, and moved from the distance measured between them
 * @param aNewPitch the distance apart, center to center, to lay them at: the new gap plus the new width
 * @return the two members laid again, or nothing when a member would fold: a segment would turn round or vanish, or
 *         would cross the member's own track
 */
std::optional<RELAID_PAIR> RelayPair( const SHAPE_LINE_CHAIN& aP, const SHAPE_LINE_CHAIN& aN, int aOldPitch,
                                      int aNewPitch );

} // namespace PNS

#endif // PNS_PAIR_RELAY_H

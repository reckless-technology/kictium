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

#ifndef PCB_MOVE_PLACEMENT_H
#define PCB_MOVE_PLACEMENT_H

#include <vector>

#include <math/box2.h>
#include <math/vector2d.h>

#include <wx/string.h>


/**
 * @file pcb_move_placement.h
 * How a moving part meets the parts around it, decided on boxes alone so that no window is needed: what `R` cycles
 * (ignore the other parts, avoid them, push them away) and the snap toggles `Ctrl+E` offers. The tool turns each
 * footprint into the box of its courtyard, or of its body when it has none.
 */

/// What a moving part does about the parts it meets, in the order `R` cycles them
enum class COMPONENT_PUSH_MODE
{
    IGNORE_OTHERS, ///< it passes over them
    AVOID,         ///< it stops where its courtyard touches another's
    PUSH           ///< it pushes the parts in its way ahead of it
};

/// The mode after this one, the first after the last
COMPONENT_PUSH_MODE NextComponentPushMode( COMPONENT_PUSH_MODE aMode );

/// The mode as the heads-up display words it: "Ignore", "Avoid", "Push"
wxString ComponentPushModeName( COMPONENT_PUSH_MODE aMode );

/// True if the boxes share area. Boxes that only touch do not overlap.
bool BoxesOverlap( const BOX2I& aFirst, const BOX2I& aSecond );

/**
 * The most of \a aMovement the moving boxes can make without coming to overlap a box they did not already overlap.
 * The move stops at first contact and the rest of it slides along the box it met, whichever of the two axes goes
 * further. Boxes the movers overlap at the start are not obstacles, so a part that began overlapping can still leave.
 */
VECTOR2I LimitMovementByAvoid( const std::vector<BOX2I>& aMovers, const std::vector<BOX2I>& aOthers,
                               const VECTOR2I& aMovement );

/// A part the moving ones may push
struct PUSHABLE_BODY
{
    BOX2I m_box;
    bool  m_isFixed = false; ///< locked: it cannot be pushed, and what would push it is blocked
};

/// What pushing did to the other parts
struct PUSH_RESULT
{
    bool                  m_isBlocked = false; ///< a fixed part is in the way, or the pushing did not settle
    std::vector<VECTOR2I> m_shifts;            ///< how far each of the other parts moves, in their order
};

/// How many parts may push one another in a chain before the push is called blocked
constexpr int MAX_PUSH_DEPTH = 8;

/**
 * Push the other parts out of the moving ones' way.
 *
 * Each part a moving box overlaps moves by the least translation that clears it, in a direction its pusher is
 * heading: a part is never pulled toward the thing pushing it. A part so moved pushes the parts it now overlaps in
 * turn, the same way, to at most MAX_PUSH_DEPTH links of a chain. The result is blocked if a fixed part would have to
 * move, if a chain is longer, or if a pushed part ends up overlapping a moving one.
 *
 * @param aMovers the moving boxes where the move has put them.
 * @param aMovement the move, which says which way the pushing goes.
 */
PUSH_RESULT SolvePush( const std::vector<BOX2I>& aMovers, const std::vector<PUSHABLE_BODY>& aOthers,
                       const VECTOR2I& aMovement );

/**
 * The movement to make in Push mode: \a aMovement if the parts in the way can all be pushed, else the largest of its
 * halves, quarters and so on that they can, else none.
 *
 * @param aMovers the moving boxes before the move.
 * @param[out] aResult the push that goes with the movement returned.
 */
VECTOR2I LimitMovementByPush( const std::vector<BOX2I>& aMovers, const std::vector<PUSHABLE_BODY>& aOthers,
                              const VECTOR2I& aMovement, PUSH_RESULT& aResult );


#endif // PCB_MOVE_PLACEMENT_H

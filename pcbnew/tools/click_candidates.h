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

#ifndef CLICK_CANDIDATES_H
#define CLICK_CANDIDATES_H

#include <vector>

#include <layer_ids.h>
#include <math/vector2d.h>

class BOARD_ITEM;

/**
 * The order in which repeated clicks at one point step through the items under it, as Altium does:
 * the active layer's items first, and within them (and then within the rest) the kinds a person aims at
 * before the ones that lie behind them.
 *
 * The order is a pure function of the items, the active layer and the point, so what a click selects
 * can be tested without an editor.
 */
class CLICK_CANDIDATES
{
public:
    /**
     * Sort aItems into the order a click cycles through them.
     *
     * Items on the active layer (a footprint counts when something of it on that layer lies under aWhere)
     * come before the others. Within each group the kinds run pads and vias, tracks and arcs, footprints,
     * graphics and text, other items, and zones last, so a part is picked before the pour under it. Items of
     * one kind keep their incoming order.
     *
     * @param aItems the items under the click, in collection order.
     * @param aActiveLayer the layer the user is working on.
     * @param aWhere the point clicked.
     * @param aAccuracy the hit-test slop used to decide whether a footprint is on the layer at aWhere.
     * @param aAreFootprintChildrenLocked true (the board editor) to treat a footprint's pads, graphics and text
     *        as the footprint, as Altium's locked primitives do: each is replaced by its footprint, once, and the
     *        footprint counts as on the active layer when the child hit is. Free pads are unaffected. False in the
     *        footprint editor, where the pads are the objects.
     */
    static std::vector<BOARD_ITEM*> Order( const std::vector<BOARD_ITEM*>& aItems, PCB_LAYER_ID aActiveLayer,
                                           const VECTOR2I& aWhere, int aAccuracy,
                                           bool aAreFootprintChildrenLocked = true );

    /// Lower is picked first; zones last.
    static int KindRank( const BOARD_ITEM& aItem );
};


/**
 * Remembers where the last click landed and which candidate it took, so that a click at the same place
 * takes the next one down and wraps at the bottom.
 */
class CLICK_CYCLE
{
public:
    /**
     * The candidate this click takes.
     *
     * A click within aSlop of the last one, on the same ordered candidates, takes the next after the last
     * one taken; any other click takes the first.
     *
     * @param aWhere the point clicked.
     * @param aOrdered the candidates, in CLICK_CANDIDATES::Order() order; must not be empty.
     * @param aSlop how far the pointer may drift between two clicks that still count as one spot.
     */
    BOARD_ITEM* Next( const VECTOR2I& aWhere, const std::vector<BOARD_ITEM*>& aOrdered, int aSlop );

    /// Forget the last click, so the next one starts again at the first candidate.
    void Reset();

    /// The position in the candidates of the last item taken, or -1 after a reset.
    int Index() const { return m_index; }

private:
    VECTOR2I                 m_lastPoint;
    std::vector<BOARD_ITEM*> m_lastOrdered;
    int                      m_index = -1;
};

#endif // CLICK_CANDIDATES_H

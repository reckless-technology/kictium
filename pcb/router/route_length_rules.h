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

#ifndef ROUTE_LENGTH_RULES_H
#define ROUTE_LENGTH_RULES_H

#include <optional>

#include <core/minoptmax.h>

class BOARD_CONNECTED_ITEM;

/**
 * The length and skew rules the routing line judges a route by, each as DRC applies it (#519): found once when a route
 * starts on a net, from an item of the net (and of a pair's other net).
 */
struct ROUTE_LENGTH_RULES
{
    /// The net's own length rule, in its own domain, as DRC's length check judges the net
    std::optional<MINOPTMAX<int>> length;
    bool                          isLengthTimeDomain = false;

    /// A pair's other net's own length rule, likewise: DRC judges each member of a pair
    std::optional<MINOPTMAX<int>> coupledLength;
    bool                          isCoupledLengthTimeDomain = false;

    /// The pair's skew rule, unless DRC ignores it
    std::optional<MINOPTMAX<int>> skew;
    bool                          isSkewTimeDomain = false;

    /// DRC measures the pair's skew between its two members (the rule says within_diff_pairs, or covers no other
    /// net), so the line can say what DRC will; otherwise DRC measures it against the longest of every net the rule
    /// covers, and the line gives no verdict
    bool isSkewBetweenMembers = false;
};

/**
 * The rules for routing \a aItem's net, and for a pair \a aCoupledItem's: limits as the tuner takes them (from
 * PCB_TUNING_PATTERN::EvaluateRuleTarget), each judged in its own rule's domain as DRC judges it.
 *
 * @param aCoupledItem an item of a differential pair's other net, or nullptr for a single track.
 */
ROUTE_LENGTH_RULES RouteLengthRules( BOARD_CONNECTED_ITEM* aItem, BOARD_CONNECTED_ITEM* aCoupledItem );

#endif // ROUTE_LENGTH_RULES_H

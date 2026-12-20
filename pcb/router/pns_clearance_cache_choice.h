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

#ifndef PNS_CLEARANCE_CACHE_CHOICE_H
#define PNS_CLEARANCE_CACHE_CHOICE_H

/// Where the router's rule resolver keeps the clearance of a pair of items (#895).
enum class CLEARANCE_CACHE
{
    BY_ADDRESS,    ///< the long-lived cache, keyed by the items' addresses
    BY_PROPERTIES, ///< the temporary cache, keyed by the items' properties (net, layers, kind, board item)
    NONE           ///< not cached: evaluated every time
};


struct CLEARANCE_CACHE_CHOICE
{
    CLEARANCE_CACHE m_cache;
    bool            m_isGeometryKeyed; ///< the property key holds the items' geometry too (BY_PROPERTIES only)

    constexpr bool operator==( const CLEARANCE_CACHE_CHOICE& ) const = default;
};


/**
 * The cache for the clearance of a pair of items (#895), from facts about the pair and about the rules.
 *
 * The long-lived cache is keyed by address, so it takes only pairs of items that live in a node. Any other pair goes to
 * the temporary cache, which is keyed by the items' properties. A copy held by an item set or a line is new on every
 * move, so caching it by address would only fill the long-lived cache with entries that are never used again and never
 * removed. The properties do not describe a copy's geometry, so when a rule depends on geometry such a copy is not
 * cached at all, as it effectively was not when it was cached by address.
 *
 * A pair with an item in a branch node goes to the temporary cache too, unless a rule depends on geometry: such an
 * item is a copy the step made, as above, and caching it by address would miss for every copy of every step.
 *
 * The temporary cache's key holds an item's geometry only when a clearance rule can read it.
 *
 * Some facts cost a little to find, and the router asks this for every clearance, so they are given as functions,
 * called only when the choice depends on them:
 *
 * @param aHasBothItems true when the pair has two items (a clearance of one item alone is never cached).
 * @param aDoBothLiveInNode true when both items live in a node (the world or a branch of it).
 * @param aIsEitherHeldCopy returns true when either item is a copy held by something other than a node.
 * @param aIsEitherInBranch returns true when either item lives in a branch of the world.
 * @param aHasGeometryDependentRules returns true when a rule's condition depends on an item's geometry.
 * @param aDoClearanceRulesReadGeometry true when a clearance rule's condition can read an item's geometry.
 */
template <typename IS_EITHER_HELD_COPY, typename IS_EITHER_IN_BRANCH, typename HAS_GEOMETRY_DEPENDENT_RULES>
constexpr CLEARANCE_CACHE_CHOICE ChooseClearanceCache( bool aHasBothItems, bool aDoBothLiveInNode,
                                                       const IS_EITHER_HELD_COPY&          aIsEitherHeldCopy,
                                                       const IS_EITHER_IN_BRANCH&          aIsEitherInBranch,
                                                       const HAS_GEOMETRY_DEPENDENT_RULES& aHasGeometryDependentRules,
                                                       bool aDoClearanceRulesReadGeometry )
{
    const CLEARANCE_CACHE_CHOICE byProperties{ CLEARANCE_CACHE::BY_PROPERTIES, aDoClearanceRulesReadGeometry };

    if( aDoBothLiveInNode )
    {
        if( aIsEitherInBranch() && !aHasGeometryDependentRules() )
            return byProperties;

        return { CLEARANCE_CACHE::BY_ADDRESS, false };
    }

    if( !aHasBothItems || ( aIsEitherHeldCopy() && aHasGeometryDependentRules() ) )
        return { CLEARANCE_CACHE::NONE, false };

    return byProperties;
}

#endif // PNS_CLEARANCE_CACHE_CHOICE_H

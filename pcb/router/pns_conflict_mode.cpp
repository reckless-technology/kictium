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

#include "pns_conflict_mode.h"

#include <algorithm>

#include "pns_router.h"
#include "pns_routing_settings.h"

namespace PNS
{

CONFLICT_MODE ConflictModeOf( const ROUTING_SETTINGS& aSettings )
{
    switch( aSettings.Mode() )
    {
    case RM_Walkaround: return CONFLICT_MODE::WALK_AROUND;
    case RM_Shove: return CONFLICT_MODE::SHOVE;
    case RM_MarkObstacles:
    default: return aSettings.GetAllowDRCViolationsSetting() ? CONFLICT_MODE::IGNORE_OBSTACLES : CONFLICT_MODE::STOP;
    }
}


void SetConflictMode( ROUTING_SETTINGS& aSettings, CONFLICT_MODE aMode )
{
    switch( aMode )
    {
    case CONFLICT_MODE::IGNORE_OBSTACLES:
        aSettings.SetMode( RM_MarkObstacles );
        aSettings.SetAllowDRCViolations( true );
        break;

    case CONFLICT_MODE::WALK_AROUND: aSettings.SetMode( RM_Walkaround ); break;

    case CONFLICT_MODE::SHOVE: aSettings.SetMode( RM_Shove ); break;

    case CONFLICT_MODE::STOP:
        aSettings.SetMode( RM_MarkObstacles );
        aSettings.SetAllowDRCViolations( false );
        break;
    }
}


CONFLICT_MODE NextConflictMode( CONFLICT_MODE aMode )
{
    const auto it = std::find( CONFLICT_MODE_CYCLE.begin(), CONFLICT_MODE_CYCLE.end(), aMode );

    if( it == CONFLICT_MODE_CYCLE.end() || std::next( it ) == CONFLICT_MODE_CYCLE.end() )
        return CONFLICT_MODE_CYCLE.front();

    return *std::next( it );
}


CONFLICT_MODE CycleConflictMode( ROUTER& aRouter, const VECTOR2I& aCursor, ITEM* aEndItem )
{
    const CONFLICT_MODE next = NextConflictMode( ConflictModeOf( aRouter.Settings() ) );

    SetConflictMode( aRouter.Settings(), next );

    // The placer reads the mode on every move; laid again from its last fixed point, the route is as one laid in the new
    // mode, where a move alone would keep a tail laid in the old one
    aRouter.LayRouteAgain( aCursor, aEndItem );

    return next;
}

} // namespace PNS

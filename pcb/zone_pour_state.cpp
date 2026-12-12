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

#include "zone_pour_state.h"

#include <algorithm>
#include <set>

#include <board.h>
#include <zone.h>
#include <wx/intl.h>


namespace POLYGON_POURS
{

bool IsPour( const ZONE& aZone )
{
    return !aZone.GetIsRuleArea() && !aZone.IsTeardropArea() && !aZone.GetParentFootprint() && aZone.IsOnCopperLayer();
}


bool IsModified( const ZONE& aZone )
{
    return IsPour( aZone ) && !aZone.IsShelved() && ( aZone.NeedRefill() || !aZone.IsFilled() );
}


std::vector<ZONE*> ModifiedPours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsModified( *zone ) )
            pours.push_back( zone );
    }

    return pours;
}


std::vector<ZONE*> ShelvablePours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && !zone->IsShelved() )
            pours.push_back( zone );
    }

    return pours;
}


std::vector<ZONE*> ShelvedPours( const BOARD& aBoard )
{
    std::vector<ZONE*> pours;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && zone->IsShelved() )
            pours.push_back( zone );
    }

    return pours;
}


COUNTS Count( const BOARD& aBoard, const std::vector<ZONE*>* aSelected )
{
    COUNTS counts;

    for( ZONE* zone : aBoard.Zones() )
    {
        if( !IsPour( *zone ) )
            continue;

        ++counts.m_all;

        if( zone->IsShelved() )
            ++counts.m_shelved;
        else
            ++counts.m_shelvable;

        if( IsModified( *zone ) )
            ++counts.m_modified;
    }

    if( aSelected )
    {
        for( ZONE* zone : *aSelected )
        {
            if( IsPour( *zone ) && !zone->IsShelved() )
                ++counts.m_selected;
        }
    }

    return counts;
}


void Shelve( ZONE& aZone )
{
    aZone.UnFill();
    aZone.SetShelved( true );
}


void Restore( ZONE& aZone )
{
    aZone.SetShelved( false );
    aZone.UnFill();
    aZone.SetNeedRefill( true );
}


wxString RepourAllCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "Repour &All %d Polygon(s)" ), aCounts.m_shelvable );
}


wxString RepourSelectedCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "&Repour Selected %d Polygon(s)" ), aCounts.m_selected );
}


wxString RepourModifiedCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "Repour M&odified %d Polygon(s)" ), aCounts.m_modified );
}


wxString ShelveCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "S&helve %d Polygon(s)" ), aCounts.m_shelvable );
}


wxString RestoreCaption( const COUNTS& aCounts )
{
    return wxString::Format( _( "R&estore %d Shelved Polygon(s)" ), aCounts.m_shelved );
}


wxString RepouringStatusText()
{
    return _( "Repouring all polygons..." );
}


void ApplyShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds )
{
    std::set<wxString> shelved( aIds.begin(), aIds.end() );

    for( ZONE* zone : aBoard.Zones() )
    {
        if( IsPour( *zone ) && shelved.count( zone->m_Uuid.AsString() ) > 0 )
            Shelve( *zone );
    }
}


bool MigrateShelvedIds( BOARD& aBoard, const std::vector<wxString>& aIds )
{
    if( aIds.empty() || !ShelvedPours( aBoard ).empty() )
        return false;

    ApplyShelvedIds( aBoard, aIds );

    return !ShelvedPours( aBoard ).empty();
}


void UnfillShelved( BOARD& aBoard )
{
    for( ZONE* zone : ShelvedPours( aBoard ) )
    {
        // Another program may have refilled a shelved pour; the fill is not kept
        if( zone->IsFilled() )
            zone->UnFill();
    }
}

} // namespace POLYGON_POURS

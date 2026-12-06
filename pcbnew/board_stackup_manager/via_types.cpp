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


#include "via_types.h"

#include <algorithm>

#include <board.h>
#include <i18n_utility.h>
#include <wx/intl.h>
#include <pcb_track.h>


std::vector<PCB_LAYER_ID> CopperStackOf( int aCopperLayerCount )
{
    std::vector<PCB_LAYER_ID> stack;

    if( aCopperLayerCount < 2 )
        return stack;

    stack.push_back( F_Cu );

    for( int inner = 0; inner < aCopperLayerCount - 2; ++inner )
        stack.push_back( static_cast<PCB_LAYER_ID>( In1_Cu + 2 * inner ) );

    stack.push_back( B_Cu );
    return stack;
}


static wxString spanName( VIATYPE aType, int aFirst, int aLast )
{
    wxString kind;

    switch( aType )
    {
    case VIATYPE::THROUGH: kind = _( "Thru" ); break;
    case VIATYPE::BLIND: kind = _( "Blind" ); break;
    default: kind = _( "Buried" ); break;
    }

    return wxString::Format( wxT( "%s %d:%d" ), kind, aFirst, aLast );
}


static VIATYPE typeOfSpan( int aFirst, int aLast, int aCount )
{
    if( aFirst == 1 && aLast == aCount )
        return VIATYPE::THROUGH;

    if( aFirst == 1 || aLast == aCount )
        return VIATYPE::BLIND;

    return VIATYPE::BURIED;
}


std::vector<VIA_TYPE_ROW> BuildViaTypes( const std::vector<PCB_LAYER_ID>& aCopperLayers )
{
    std::vector<VIA_TYPE_ROW> rows;
    const int                 count = static_cast<int>( aCopperLayers.size() );

    if( count < 2 )
        return rows;

    // The through via first, then the spans by their first layer
    for( int first = 1; first < count; ++first )
    {
        for( int last = first + 1; last <= count; ++last )
        {
            VIA_TYPE_ROW row;

            row.m_type = typeOfSpan( first, last, count );
            row.m_name = spanName( row.m_type, first, last );
            row.m_firstPosition = first;
            row.m_lastPosition = last;
            row.m_firstLayer = aCopperLayers[first - 1];
            row.m_lastLayer = aCopperLayers[last - 1];
            row.m_microvia = ( first == 1 || last == count ) && last - first == 1 && count > 2;

            const int mirrorFirst = count + 1 - last;
            const int mirrorLast = count + 1 - first;

            if( mirrorFirst != first || mirrorLast != last )
                row.m_mirrorName = spanName( typeOfSpan( mirrorFirst, mirrorLast, count ), mirrorFirst, mirrorLast );

            rows.push_back( row );
        }
    }

    // The through via leads, the rest keep the order above
    std::ranges::stable_partition( rows,
                                   []( const VIA_TYPE_ROW& aRow )
                                   {
                                       return aRow.m_type == VIATYPE::THROUGH;
                                   } );

    return rows;
}


int CountViasOnSpan( const BOARD& aBoard, PCB_LAYER_ID aFirst, PCB_LAYER_ID aLast )
{
    int count = 0;

    for( const PCB_TRACK* track : aBoard.Tracks() )
    {
        if( track->Type() != PCB_VIA_T )
            continue;

        PCB_LAYER_ID top = UNDEFINED_LAYER;
        PCB_LAYER_ID bottom = UNDEFINED_LAYER;

        static_cast<const PCB_VIA*>( track )->LayerPair( &top, &bottom );

        if( ( top == aFirst && bottom == aLast ) || ( top == aLast && bottom == aFirst ) )
            ++count;
    }

    return count;
}

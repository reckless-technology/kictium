/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "pcb_move_modes.h"

#include <limits>
#include <footprint.h>

#include <i18n_utility.h>
#include <wx/intl.h>


NET_LINE_CONNECT_MODE NextNetLineConnectMode( NET_LINE_CONNECT_MODE aMode )
{
    switch( aMode )
    {
    case NET_LINE_CONNECT_MODE::PAD_TO_PAD: return NET_LINE_CONNECT_MODE::BREAKS;
    case NET_LINE_CONNECT_MODE::BREAKS: return NET_LINE_CONNECT_MODE::HIDDEN;
    case NET_LINE_CONNECT_MODE::HIDDEN: return NET_LINE_CONNECT_MODE::PAD_TO_PAD;
    }

    return NET_LINE_CONNECT_MODE::PAD_TO_PAD;
}


wxString NetLineConnectModeName( NET_LINE_CONNECT_MODE aMode )
{
    switch( aMode )
    {
    case NET_LINE_CONNECT_MODE::PAD_TO_PAD: return _( "Pad To Pad" );
    case NET_LINE_CONNECT_MODE::BREAKS: return _( "Breaks" );
    case NET_LINE_CONNECT_MODE::HIDDEN: return _( "Hidden" );
    }

    return wxEmptyString;
}


std::vector<NET_LINE> PadToPadLines( const std::vector<MOVING_PAD_POINT>&        aMovingPads,
                                     const std::map<int, std::vector<VECTOR2I>>& aStayingPads )
{
    std::vector<NET_LINE> lines;

    for( const MOVING_PAD_POINT& moving : aMovingPads )
    {
        if( moving.m_netCode <= 0 )
            continue;

        auto staying = aStayingPads.find( moving.m_netCode );

        if( staying == aStayingPads.end() )
            continue;

        const int nearest = NearestPointIndex( staying->second, moving.m_position );

        if( nearest >= 0 )
            lines.push_back( { moving.m_netCode, moving.m_position, staying->second[nearest] } );
    }

    return lines;
}


int NearestPointIndex( const std::vector<VECTOR2I>& aPoints, const VECTOR2I& aPoint )
{
    int                     nearest = -1;
    VECTOR2I::extended_type nearestDistance = std::numeric_limits<VECTOR2I::extended_type>::max();

    for( size_t index = 0; index < aPoints.size(); ++index )
    {
        const VECTOR2I::extended_type distance = ( aPoints[index] - aPoint ).SquaredEuclideanNorm();

        if( distance < nearestDistance )
        {
            nearestDistance = distance;
            nearest = static_cast<int>( index );
        }
    }

    return nearest;
}


void ApplyMoveHandOverPose( const MOVE_HAND_OVER_POSE& aPose )
{
    FOOTPRINT* footprint = aPose.footprint;

    // The flip's own turn is overwritten by the orientation set after it, so the direction does not matter
    if( footprint->IsFlipped() != aPose.isFlipped )
        footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );

    footprint->SetOrientation( aPose.orientation );
    footprint->SetPosition( aPose.position );
}

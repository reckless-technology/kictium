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


#include "pcb_move_placement.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

#include <wx/translation.h>
#include <wx/intl.h>


COMPONENT_PUSH_MODE NextComponentPushMode( COMPONENT_PUSH_MODE aMode )
{
    switch( aMode )
    {
    case COMPONENT_PUSH_MODE::IGNORE_OTHERS: return COMPONENT_PUSH_MODE::AVOID;
    case COMPONENT_PUSH_MODE::AVOID: return COMPONENT_PUSH_MODE::PUSH;
    case COMPONENT_PUSH_MODE::PUSH: break;
    }

    return COMPONENT_PUSH_MODE::IGNORE_OTHERS;
}


wxString ComponentPushModeName( COMPONENT_PUSH_MODE aMode )
{
    switch( aMode )
    {
    case COMPONENT_PUSH_MODE::IGNORE_OTHERS: return _( "Ignore" );
    case COMPONENT_PUSH_MODE::AVOID: return _( "Avoid" );
    case COMPONENT_PUSH_MODE::PUSH: break;
    }

    return _( "Push" );
}


namespace
{

BOX2I normalized( BOX2I aBox )
{
    aBox.Normalize();
    return aBox;
}


bool anyOverlap( const std::vector<BOX2I>& aBoxes, const BOX2I& aOther )
{
    return std::any_of( aBoxes.begin(), aBoxes.end(),
                        [&]( const BOX2I& aBox )
                        {
                            return BoxesOverlap( aBox, aOther );
                        } );
}


std::vector<BOX2I> offsetBoxes( const std::vector<BOX2I>& aBoxes, const VECTOR2I& aOffset )
{
    std::vector<BOX2I> moved = aBoxes;

    for( BOX2I& box : moved )
        box.Offset( aOffset );

    return moved;
}


/// The fraction of \a aMovement, from 0 to 1, at which \a aMover first comes to overlap \a aBlocker; 1 if it never does
double contactFraction( const BOX2I& aMover, const BOX2I& aBlocker, const VECTOR2I& aMovement )
{
    double enter = 0.0;
    double exit = std::numeric_limits<double>::infinity();

    for( int axis = 0; axis < 2; ++axis )
    {
        const double moverLow = axis == 0 ? aMover.GetLeft() : aMover.GetTop();
        const double moverHigh = axis == 0 ? aMover.GetRight() : aMover.GetBottom();
        const double blockerLow = axis == 0 ? aBlocker.GetLeft() : aBlocker.GetTop();
        const double blockerHigh = axis == 0 ? aBlocker.GetRight() : aBlocker.GetBottom();
        const double travel = axis == 0 ? aMovement.x : aMovement.y;

        if( travel == 0.0 )
        {
            if( !( moverLow < blockerHigh && blockerLow < moverHigh ) )
                return 1.0;

            continue;
        }

        const double first = ( travel > 0 ? blockerLow - moverHigh : blockerHigh - moverLow ) / travel;
        const double last = ( travel > 0 ? blockerHigh - moverLow : blockerLow - moverHigh ) / travel;

        enter = std::max( enter, first );
        exit = std::min( exit, last );
    }

    return enter < exit && enter < 1.0 ? enter : 1.0;
}


double freeFraction( const std::vector<BOX2I>& aMovers, const std::vector<BOX2I>& aBlockers, const VECTOR2I& aMovement )
{
    double fraction = 1.0;

    for( const BOX2I& mover : aMovers )
    {
        for( const BOX2I& blocker : aBlockers )
            fraction = std::min( fraction, contactFraction( mover, blocker, aMovement ) );
    }

    return fraction;
}


/// A fraction of a movement, rounded toward zero so that it never goes past where the fraction says
VECTOR2I advance( const VECTOR2I& aMovement, double aFraction )
{
    if( aFraction >= 1.0 )
        return aMovement;

    return VECTOR2I( static_cast<int>( std::trunc( aMovement.x * aFraction ) ),
                     static_cast<int>( std::trunc( aMovement.y * aFraction ) ) );
}


/// The least translation of \a aBody that clears \a aPusher, in a direction \a aDirection heads in
VECTOR2I clearingShift( const BOX2I& aPusher, const BOX2I& aBody, const VECTOR2I& aDirection )
{
    const bool isAnyDirection = aDirection.x == 0 && aDirection.y == 0;

    VECTOR2I  best;
    long long bestDistance = std::numeric_limits<long long>::max();

    const auto consider = [&]( bool aIsAllowed, long long aDistance, const VECTOR2I& aShift )
    {
        if( ( aIsAllowed || isAnyDirection ) && aDistance < bestDistance )
        {
            bestDistance = aDistance;
            best = aShift;
        }
    };

    const long long right = static_cast<long long>( aPusher.GetRight() ) - aBody.GetLeft();
    const long long left = static_cast<long long>( aBody.GetRight() ) - aPusher.GetLeft();
    const long long down = static_cast<long long>( aPusher.GetBottom() ) - aBody.GetTop();
    const long long up = static_cast<long long>( aBody.GetBottom() ) - aPusher.GetTop();

    consider( aDirection.x > 0, right, VECTOR2I( static_cast<int>( right ), 0 ) );
    consider( aDirection.x < 0, left, VECTOR2I( -static_cast<int>( left ), 0 ) );
    consider( aDirection.y > 0, down, VECTOR2I( 0, static_cast<int>( down ) ) );
    consider( aDirection.y < 0, up, VECTOR2I( 0, -static_cast<int>( up ) ) );

    return best;
}

} // namespace


bool BoxesOverlap( const BOX2I& aFirst, const BOX2I& aSecond )
{
    const BOX2I first = normalized( aFirst );
    const BOX2I second = normalized( aSecond );

    return first.GetLeft() < second.GetRight() && second.GetLeft() < first.GetRight()
           && first.GetTop() < second.GetBottom() && second.GetTop() < first.GetBottom();
}


VECTOR2I LimitMovementByAvoid( const std::vector<BOX2I>& aMovers, const std::vector<BOX2I>& aOthers,
                               const VECTOR2I& aMovement )
{
    if( aMovement.x == 0 && aMovement.y == 0 )
        return aMovement;

    std::vector<BOX2I> movers;
    std::vector<BOX2I> blockers;

    for( const BOX2I& mover : aMovers )
        movers.push_back( normalized( mover ) );

    for( const BOX2I& other : aOthers )
    {
        if( !anyOverlap( movers, other ) )
            blockers.push_back( normalized( other ) );
    }

    const double fraction = freeFraction( movers, blockers, aMovement );

    if( fraction >= 1.0 )
        return aMovement;

    // Stopped at first contact; what is left of the movement slides along what was met
    const VECTOR2I contact = advance( aMovement, fraction );
    const VECTOR2I rest = aMovement - contact;

    const auto slide = [&]( bool aIsXFirst )
    {
        VECTOR2I position = contact;
        VECTOR2I steps[2] = { VECTOR2I( rest.x, 0 ), VECTOR2I( 0, rest.y ) };

        if( !aIsXFirst )
            std::swap( steps[0], steps[1] );

        for( const VECTOR2I& step : steps )
        {
            if( step.x == 0 && step.y == 0 )
                continue;

            position += advance( step, freeFraction( offsetBoxes( movers, position ), blockers, step ) );
        }

        return position;
    };

    const VECTOR2I xFirst = slide( true );
    const VECTOR2I yFirst = slide( false );

    return xFirst.SquaredEuclideanNorm() >= yFirst.SquaredEuclideanNorm() ? xFirst : yFirst;
}


PUSH_RESULT SolvePush( const std::vector<BOX2I>& aMovers, const std::vector<PUSHABLE_BODY>& aOthers,
                       const VECTOR2I& aMovement )
{
    struct PUSHER
    {
        BOX2I    m_box;
        VECTOR2I m_direction;
        int      m_depth;
        int      m_index; ///< the other part this is, or -1 for a moving one
    };

    PUSH_RESULT        result;
    std::vector<BOX2I> boxes;
    std::deque<PUSHER> pending;

    result.m_shifts.assign( aOthers.size(), VECTOR2I() );

    for( const PUSHABLE_BODY& body : aOthers )
        boxes.push_back( normalized( body.m_box ) );

    std::vector<BOX2I> movers;

    for( const BOX2I& mover : aMovers )
    {
        movers.push_back( normalized( mover ) );
        pending.push_back( { movers.back(), aMovement, 0, -1 } );
    }

    // Every push is a step of a chain at most MAX_PUSH_DEPTH long, so this is a bound on a run that does not settle
    size_t       steps = 0;
    const size_t maxSteps = ( aOthers.size() + movers.size() + 1 ) * ( MAX_PUSH_DEPTH + 1 ) * 4;

    while( !pending.empty() )
    {
        const PUSHER pusher = pending.front();
        pending.pop_front();

        if( ++steps > maxSteps )
        {
            result.m_isBlocked = true;
            return result;
        }

        for( size_t ii = 0; ii < boxes.size(); ++ii )
        {
            if( static_cast<int>( ii ) == pusher.m_index || !BoxesOverlap( pusher.m_box, boxes[ii] ) )
                continue;

            if( aOthers[ii].m_isFixed || pusher.m_depth >= MAX_PUSH_DEPTH )
            {
                result.m_isBlocked = true;
                return result;
            }

            const VECTOR2I shift = clearingShift( pusher.m_box, boxes[ii], pusher.m_direction );

            boxes[ii].Offset( shift );
            result.m_shifts[ii] += shift;
            pending.push_back( { boxes[ii], shift, pusher.m_depth + 1, static_cast<int>( ii ) } );
        }
    }

    // A part pushed on may have been pushed into one of the movers
    for( const BOX2I& box : boxes )
    {
        if( anyOverlap( movers, box ) )
        {
            result.m_isBlocked = true;
            break;
        }
    }

    return result;
}


VECTOR2I LimitMovementByPush( const std::vector<BOX2I>& aMovers, const std::vector<PUSHABLE_BODY>& aOthers,
                              const VECTOR2I& aMovement, PUSH_RESULT& aResult )
{
    aResult = PUSH_RESULT();
    aResult.m_shifts.assign( aOthers.size(), VECTOR2I() );

    if( aMovement.x == 0 && aMovement.y == 0 )
        return aMovement;

    // The movement is made in steps no longer than half of the smallest side of a moving box, so that a part the
    // movers would cross in one go is pushed on the way rather than jumped over
    long long smallestSide = std::numeric_limits<int>::max();

    for( const BOX2I& mover : aMovers )
    {
        const BOX2I box = normalized( mover );
        smallestSide = std::min<long long>( smallestSide, std::min( box.GetWidth(), box.GetHeight() ) );
    }

    const long long stepLength = std::max<long long>( 1, smallestSide / 2 );
    const long long length = std::max( std::abs( static_cast<long long>( aMovement.x ) ),
                                       std::abs( static_cast<long long>( aMovement.y ) ) );
    const int steps = static_cast<int>( std::clamp<long long>( ( length + stepLength - 1 ) / stepLength, 1, 256 ) );

    std::vector<PUSHABLE_BODY> current = aOthers;
    VECTOR2I                   made;

    for( int step = 1; step <= steps; ++step )
    {
        const VECTOR2I target =
                step == steps ? aMovement
                              : VECTOR2I( static_cast<int>( static_cast<long long>( aMovement.x ) * step / steps ),
                                          static_cast<int>( static_cast<long long>( aMovement.y ) * step / steps ) );

        // Where this step is blocked, as much of it as can be made, in halves
        VECTOR2I    stepMovement = target - made;
        PUSH_RESULT attempt;
        bool        isMade = false;

        for( int halvings = 0; halvings <= 6 && ( stepMovement.x != 0 || stepMovement.y != 0 ); ++halvings )
        {
            attempt = SolvePush( offsetBoxes( aMovers, made + stepMovement ), current, stepMovement );

            if( !attempt.m_isBlocked )
            {
                isMade = true;
                break;
            }

            stepMovement = VECTOR2I( stepMovement.x / 2, stepMovement.y / 2 );
        }

        if( !isMade )
            break;

        for( size_t ii = 0; ii < current.size(); ++ii )
        {
            current[ii].m_box.Offset( attempt.m_shifts[ii] );
            aResult.m_shifts[ii] += attempt.m_shifts[ii];
        }

        made += stepMovement;

        // A step cut short is where the movement ends
        if( made != target )
            break;
    }

    return made;
}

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

/**
 * Retrace Selected for differential pairs (#1094): the geometry of a pair laid again at a new width and gap.
 */

#include "pns_pair_relay.h"

#include <cmath>
#include <vector>

#include <math/util.h>

#include "pns_diff_pair.h"
#include "pns_utils.h"

namespace PNS
{

namespace
{

    /// The unit vector along @a aSeg, which has length
    VECTOR2D direction( const SEG& aSeg )
    {
        const VECTOR2D along( aSeg.B - aSeg.A );
        return along / along.EuclideanNorm();
    }


    /// Whether @a aP and @a aN run side by side: parallel, with some of each beside the other
    bool isBeside( const SEG& aP, const SEG& aN )
    {
        SEG clipP, clipN;

        return aP.ApproxParallel( aN, DIFF_PAIR::DP_PARALLELITY_THRESHOLD )
               && commonParallelProjection( aP, aN, clipP, clipN );
    }


    /// How far @a aOther's line is from @a aSeg's, signed: positive on the left of @a aSeg's direction
    double sideDistance( const SEG& aSeg, const SEG& aOther )
    {
        return direction( aSeg ).Cross( VECTOR2D( aOther.A - aSeg.A ) );
    }


    /// A move shorter than this, in internal units, is no move: the points are integers
    constexpr double NO_MOVE = 0.5;


    /// Each member's segments' moves, for the pair to stand at the new pitch; empty when a segment's partners disagree
    struct MOVES
    {
        std::vector<VECTOR2D> p; ///< by the positive member's segment index
        std::vector<VECTOR2D> n; ///< by the negative member's segment index
    };


    /**
     * The move each coupled segment makes, and none for the others.
     *
     * @return nothing when a segment has two partners that would move it differently
     */
    std::optional<MOVES> coupledMoves( const SHAPE_LINE_CHAIN& aP, const SHAPE_LINE_CHAIN& aN, int aOldPitch,
                                       int aNewPitch )
    {
        MOVES moves{ std::vector<VECTOR2D>( aP.SegmentCount() ), std::vector<VECTOR2D>( aN.SegmentCount() ) };
        std::vector<bool> isPMoved( aP.SegmentCount() ), isNMoved( aN.SegmentCount() );
        const double      tolerance = aOldPitch / 10.0;

        // A segment moved by two partners must be moved the same way by both
        auto setMove =
                [&]( std::vector<VECTOR2D>& aMoves, std::vector<bool>& aIsMoved, int aIndex, const VECTOR2D& aMove )
        {
            if( aIsMoved[aIndex] && ( aMoves[aIndex] - aMove ).EuclideanNorm() >= 1.0 )
                return false;

            aMoves[aIndex] = aMove;
            aIsMoved[aIndex] = true;
            return true;
        };

        for( int i = 0; i < aP.SegmentCount(); ++i )
        {
            const SEG segmentP = aP.CSegment( i );

            for( int j = 0; j < aN.SegmentCount(); ++j )
            {
                const SEG segmentN = aN.CSegment( j );

                if( !isBeside( segmentP, segmentN ) )
                    continue;

                // The negative member's line, measured from the positive's: its side and its distance
                const VECTOR2D along = direction( segmentP );
                const double   side = sideDistance( segmentP, segmentN );
                const double   distance = std::abs( side );

                if( std::abs( distance - aOldPitch ) > tolerance )
                    continue;

                const VECTOR2D towardN = along.Perpendicular() * ( side > 0 ? 1.0 : -1.0 );
                const double   half = ( aNewPitch - distance ) / 2.0;

                if( !setMove( moves.p, isPMoved, i, towardN * -half )
                    || !setMove( moves.n, isNMoved, j, towardN * half ) )
                    return std::nullopt;
            }
        }

        return moves;
    }


    /**
     * @a aLine with each segment moved by its move in @a aMoves, its corners where the moved segments meet, and its ends
     * where they were.
     *
     * @return nothing when it would fold
     */
    std::optional<SHAPE_LINE_CHAIN> movedLine( const SHAPE_LINE_CHAIN& aLine, const std::vector<VECTOR2D>& aMoves )
    {
        const int count = aLine.SegmentCount();

        if( count == 0 )
            return aLine;

        std::vector<VECTOR2D> points;
        std::vector<size_t>   starts( count ); // where each segment, moved, starts in points

        auto along = [&]( int aIndex )
        {
            return direction( aLine.CSegment( aIndex ) );
        };

        // The first segment's end stays on its pad or via; a moved first segment is reached by a 45-degree jog
        const VECTOR2D first( aLine.CPoint( 0 ) );
        points.push_back( first );

        if( aMoves[0].EuclideanNorm() >= NO_MOVE )
            points.push_back( first + aMoves[0] + along( 0 ) * aMoves[0].EuclideanNorm() );

        starts[0] = points.size() - 1;

        for( int index = 1; index < count; ++index )
        {
            const VECTOR2D corner( aLine.CPoint( index ) );
            const VECTOR2D before = along( index - 1 );
            const VECTOR2D after = along( index );
            const double   turn = before.Cross( after );

            // Segments in line: the line was simplified, so they meet only where neither moves or both move alike
            if( std::abs( turn ) < 1e-9 )
            {
                if( ( aMoves[index - 1] - aMoves[index] ).EuclideanNorm() >= NO_MOVE || before.Dot( after ) < 0 )
                    return std::nullopt;

                points.push_back( corner + aMoves[index] );
            }
            else
            {
                // The corner is on both segments' lines: where the two moved lines cross is the new corner
                const VECTOR2D onBefore = corner + aMoves[index - 1];
                const VECTOR2D onAfter = corner + aMoves[index];
                const double   distance = ( onAfter - onBefore ).Cross( after ) / turn;

                points.push_back( onBefore + before * distance );
            }

            starts[index] = points.size() - 1;
        }

        const VECTOR2D last( aLine.CLastPoint() );

        if( aMoves[count - 1].EuclideanNorm() >= NO_MOVE )
            points.push_back( last + aMoves[count - 1] - along( count - 1 ) * aMoves[count - 1].EuclideanNorm() );

        points.push_back( last );

        // Every segment still runs the way it ran, with some length: a moved corner past its neighbor folds the line.  A
        // guard: each fold the tests make also crosses the member's own track, which the check below finds
        for( int index = 0; index < count; ++index )
        {
            const VECTOR2D run = points[starts[index] + 1] - points[starts[index]];

            if( run.Dot( along( index ) ) < 1.0 )
                return std::nullopt;
        }

        SHAPE_LINE_CHAIN result;

        for( const VECTOR2D& point : points )
            result.Append( VECTOR2I( KiROUND( point.x ), KiROUND( point.y ) ) );

        result.Simplify();

        if( result.SelfIntersecting() )
            return std::nullopt;

        return result;
    }

} // namespace


std::optional<int> PairPitch( const SHAPE_LINE_CHAIN& aP, const SHAPE_LINE_CHAIN& aN )
{
    std::optional<double> least;

    for( int i = 0; i < aP.SegmentCount(); ++i )
    {
        if( aP.CSegment( i ).Length() == 0 )
            continue;

        for( int j = 0; j < aN.SegmentCount(); ++j )
        {
            if( aN.CSegment( j ).Length() == 0 || !isBeside( aP.CSegment( i ), aN.CSegment( j ) ) )
                continue;

            const double distance = std::abs( sideDistance( aP.CSegment( i ), aN.CSegment( j ) ) );

            if( !least || distance < *least )
                least = distance;
        }
    }

    if( !least )
        return std::nullopt;

    return KiROUND( *least );
}


std::optional<RELAID_PAIR> RelayPair( const SHAPE_LINE_CHAIN& aP, const SHAPE_LINE_CHAIN& aN, int aOldPitch,
                                      int aNewPitch )
{
    // Points in line would be corners that do not turn, and a segment of no length has no direction
    SHAPE_LINE_CHAIN p( aP ), n( aN );
    p.Simplify();
    n.Simplify();

    const std::optional<MOVES> moves = coupledMoves( p, n, aOldPitch, aNewPitch );

    if( !moves )
        return std::nullopt;

    std::optional<SHAPE_LINE_CHAIN> movedP = movedLine( p, moves->p );
    std::optional<SHAPE_LINE_CHAIN> movedN = movedLine( n, moves->n );

    if( !movedP || !movedN )
        return std::nullopt;

    return RELAID_PAIR{ *movedP, *movedN };
}

} // namespace PNS

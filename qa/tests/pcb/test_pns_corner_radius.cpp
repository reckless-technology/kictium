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
 * The radius of rounded corners' arcs (R15): what the corner builder makes of it, how the keys step it and what the
 * routing line says.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <geometry/direction45.h>
#include <geometry/shape_line_chain.h>
#include <router/pns_routing_settings.h>
#include <widgets/pcb_heads_up_model.h>


namespace
{

SHAPE_LINE_CHAIN trace( const VECTOR2I& aEnd, bool aStartDiagonal, DIRECTION_45::CORNER_MODE aMode,
                        std::optional<int> aRadius = std::nullopt )
{
    return DIRECTION_45().BuildInitialTrace( VECTOR2I( 0, 0 ), aEnd, aStartDiagonal, aMode, aRadius );
}


std::optional<int> largest( const VECTOR2I& aEnd, bool aStartDiagonal, DIRECTION_45::CORNER_MODE aMode )
{
    return DIRECTION_45().LargestCornerRadius( VECTOR2I( 0, 0 ), aEnd, aStartDiagonal, aMode );
}


/// Ends in every octant, with unequal sides
const std::vector<VECTOR2I> ENDS = { { 3000000, 1000000 },  { 1000000, 3000000 },   { -3000000, 1000000 },
                                     { -1000000, 3000000 }, { -3000000, -1000000 }, { -1000000, -3000000 },
                                     { 3000000, -1000000 }, { 1000000, -3000000 } };

} // namespace


BOOST_AUTO_TEST_SUITE( PNSCornerRadius )


BOOST_AUTO_TEST_CASE( ARadiusThatDoesNotFitIsTheArcOfNoRadius )
{
    for( DIRECTION_45::CORNER_MODE mode : { DIRECTION_45::ROUNDED_45, DIRECTION_45::ROUNDED_90 } )
    {
        for( bool isDiagonalFirst : { false, true } )
        {
            for( const VECTOR2I& end : ENDS )
            {
                const std::optional<int> fits = largest( end, isDiagonalFirst, mode );
                BOOST_REQUIRE( fits );

                const SHAPE_LINE_CHAIN unset = trace( end, isDiagonalFirst, mode );

                BOOST_REQUIRE_EQUAL( unset.ArcCount(), 1u );
                // the largest is the radius the arc has without a value
                BOOST_CHECK_LE( std::abs( unset.Arc( 0 ).GetRadius() - *fits ), 10 );
                BOOST_CHECK( trace( end, isDiagonalFirst, mode, *fits ).CPoints() == unset.CPoints() );
                BOOST_CHECK( trace( end, isDiagonalFirst, mode, 100000000 ).CPoints() == unset.CPoints() );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( ASmallerRadiusLeavesStraightLegs )
{
    for( DIRECTION_45::CORNER_MODE mode : { DIRECTION_45::ROUNDED_45, DIRECTION_45::ROUNDED_90 } )
    {
        const DIRECTION_45::CORNER_MODE mitered =
                mode == DIRECTION_45::ROUNDED_45 ? DIRECTION_45::MITERED_45 : DIRECTION_45::MITERED_90;

        for( bool isDiagonalFirst : { false, true } )
        {
            for( const VECTOR2I& end : ENDS )
            {
                const SHAPE_LINE_CHAIN sharp = trace( end, isDiagonalFirst, mitered );
                const SHAPE_LINE_CHAIN rounded = trace( end, isDiagonalFirst, mode, 200000 );

                BOOST_TEST_CONTEXT( end.x << " " << end.y << " " << isDiagonalFirst << " " << mode )
                {
                    BOOST_REQUIRE_EQUAL( rounded.ArcCount(), 1u );
                    BOOST_CHECK_LE( std::abs( rounded.Arc( 0 ).GetRadius() - 200000 ), 20 );
                    BOOST_CHECK( rounded.CPoint( 0 ) == VECTOR2I( 0, 0 ) );
                    BOOST_CHECK( rounded.CLastPoint() == end );

                    // the arc starts on the first leg and ends on the second, each tangent to it
                    BOOST_CHECK_LE( sharp.CSegment( 0 ).Distance( rounded.Arc( 0 ).GetP0() ), 2 );
                    BOOST_CHECK_LE( sharp.CSegment( 1 ).Distance( rounded.Arc( 0 ).GetP1() ), 2 );
                }
            }
        }
    }

    // by numbers: 2 mm straight, then 1 mm of diagonal; a radius of 1 mm takes tan(22.5) mm of each leg
    const SHAPE_LINE_CHAIN corner = trace( { 3000000, 1000000 }, false, DIRECTION_45::ROUNDED_45, 1000000 );

    BOOST_REQUIRE_EQUAL( corner.ArcCount(), 1u );
    BOOST_CHECK( corner.Arc( 0 ).GetP0() == VECTOR2I( 1585786, 0 ) );
    BOOST_CHECK( corner.Arc( 0 ).GetP1() == VECTOR2I( 2292893, 292893 ) );

    const SHAPE_LINE_CHAIN square = trace( { 3000000, 1000000 }, false, DIRECTION_45::ROUNDED_90, 250000 );

    BOOST_REQUIRE_EQUAL( square.ArcCount(), 1u );
    BOOST_CHECK( square.Arc( 0 ).GetP0() == VECTOR2I( 2750000, 0 ) );
    BOOST_CHECK( square.Arc( 0 ).GetP1() == VECTOR2I( 3000000, 250000 ) );
}


BOOST_AUTO_TEST_CASE( NoRadiusIsASharpCornerAndAShortLegBoundsTheArc )
{
    const SHAPE_LINE_CHAIN sharp = trace( { 3000000, 1000000 }, false, DIRECTION_45::MITERED_45 );

    for( int radius : { 0, 1 } )
        BOOST_CHECK( trace( { 3000000, 1000000 }, false, DIRECTION_45::ROUNDED_45, radius ).CPoints()
                     == sharp.CPoints() );

    // legs of a few units: a large radius is the arc of no radius
    for( DIRECTION_45::CORNER_MODE mode : { DIRECTION_45::ROUNDED_45, DIRECTION_45::ROUNDED_90 } )
    {
        BOOST_CHECK( trace( { 3000, 1000 }, false, mode, 1000000 ).CPoints()
                     == trace( { 3000, 1000 }, false, mode ).CPoints() );
    }

    // a straight segment has no corner, and no radius
    BOOST_CHECK( !largest( { 3000000, 0 }, false, DIRECTION_45::ROUNDED_45 ) );
    BOOST_CHECK_EQUAL( trace( { 3000000, 0 }, false, DIRECTION_45::ROUNDED_45, 100000 ).PointCount(), 2 );

    // a value changes no corner of a mode without arcs
    BOOST_CHECK( trace( { 3000000, 1000000 }, false, DIRECTION_45::MITERED_45, 200000 ).CPoints() == sharp.CPoints() );
}


BOOST_AUTO_TEST_CASE( TheKeysStepFromTheRadiusShown )
{
    using PNS::StepCornerRadius;

    const std::optional<int> fits = 1050;

    // with no value the arc is the largest already; smaller starts from what is shown
    BOOST_CHECK( !StepCornerRadius( std::nullopt, fits, true, 100 ) );
    BOOST_CHECK_EQUAL( StepCornerRadius( std::nullopt, fits, false, 100 ).value(), 1000 );
    BOOST_CHECK_EQUAL( StepCornerRadius( std::nullopt, 1000, false, 100 ).value(), 900 );
    BOOST_CHECK( !StepCornerRadius( std::nullopt, std::nullopt, false, 100 ) );

    // to the next multiple of the step
    BOOST_CHECK_EQUAL( StepCornerRadius( 250, fits, true, 100 ).value(), 300 );
    BOOST_CHECK_EQUAL( StepCornerRadius( 250, fits, false, 100 ).value(), 200 );
    BOOST_CHECK_EQUAL( StepCornerRadius( 300, fits, true, 100 ).value(), 400 );

    // growing to the largest that fits is the largest that fits again, and so does a value beyond it
    BOOST_CHECK( !StepCornerRadius( 1000, fits, true, 100 ) );
    BOOST_CHECK( !StepCornerRadius( 5000, fits, true, 100 ) );
    BOOST_CHECK_EQUAL( StepCornerRadius( 5000, fits, false, 100 ).value(), 1000 );

    // not below a sharp corner
    BOOST_CHECK_EQUAL( StepCornerRadius( 50, fits, false, 100 ).value(), 0 );
    BOOST_CHECK_EQUAL( StepCornerRadius( 0, fits, false, 100 ).value(), 0 );

    // with no corner on the cursor a value set still steps
    BOOST_CHECK_EQUAL( StepCornerRadius( 300, std::nullopt, true, 100 ).value(), 400 );
}


BOOST_AUTO_TEST_CASE( TheRoutingLineSaysTheRadiusWhileItIsSet )
{
    HEADS_UP_ROUTE route;
    route.cornerMode = HEADS_UP_CORNER_MODE::ROUNDED_45;

    const auto line = [&]()
    {
        return BuildHeadsUpRouteLines( route, EDA_UNITS::MILS ).front();
    };

    BOOST_CHECK( !line().Contains( wxS( "radius" ) ) );

    route.cornerRadius = 10 * 25400;
    route.largestCornerRadius = 20 * 25400;
    BOOST_CHECK( line().Contains( wxS( "45-degree rounded radius 10" ) ) );
    BOOST_CHECK( !line().Contains( wxS( "fits" ) ) );

    route.largestCornerRadius = 6 * 25400;
    BOOST_CHECK( line().Contains( wxS( "fits" ) ) );

    route.cornerMode = HEADS_UP_CORNER_MODE::MITERED_45;
    BOOST_CHECK( !line().Contains( wxS( "radius" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

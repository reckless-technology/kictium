/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2026 The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <boost/test/unit_test.hpp>

#include <pcb_shape.h>
#include <fix_board_shape.h>

// Coordinates are in nanometres.  The weld cap is 0.01 mm (10000 nm).
// The chaining value is large so the ends always get paired and only the gap size decides.
static const int CHAINING = 3000000; // 3 mm, the Heal Shapes default

BOOST_AUTO_TEST_SUITE( ConnectBoardShapesTests )


// A hairline gap between two near-straight facets should weld the closest ends together.
BOOST_AUTO_TEST_CASE( HairlineCollinearGapWelds )
{
    PCB_SHAPE a( nullptr, SHAPE_T::SEGMENT );
    a.SetStart( VECTOR2I( 0, 0 ) );
    a.SetEnd( VECTOR2I( 1000000, 10000 ) );

    PCB_SHAPE b( nullptr, SHAPE_T::SEGMENT );
    b.SetStart( VECTOR2I( 1000100, 10100 ) ); // 141 nm diagonal gap from a.end
    b.SetEnd( VECTOR2I( 2000100, 20100 ) );   // same direction as a -> angle ~0

    std::vector<PCB_SHAPE*> shapes{ &a, &b };
    ConnectBoardShapes( shapes, CHAINING );

    BOOST_CHECK( a.GetEnd() == b.GetStart() );
    BOOST_CHECK_EQUAL( a.GetEnd().x, 1000050 );
    BOOST_CHECK_EQUAL( a.GetEnd().y, 10050 );
}


// A big gap is a real feature (a slot or neck), not rounding noise, so leave it alone.
BOOST_AUTO_TEST_CASE( LargeCollinearGapSurvives )
{
    PCB_SHAPE a( nullptr, SHAPE_T::SEGMENT );
    a.SetStart( VECTOR2I( 0, 0 ) );
    a.SetEnd( VECTOR2I( 1000000, 10000 ) );

    PCB_SHAPE b( nullptr, SHAPE_T::SEGMENT );
    b.SetStart( VECTOR2I( 2000000, 20000 ) ); // ~1 mm gap, well over the 0.01 mm cap
    b.SetEnd( VECTOR2I( 3000000, 30000 ) );

    std::vector<PCB_SHAPE*> shapes{ &a, &b };
    ConnectBoardShapes( shapes, CHAINING );

    BOOST_CHECK_EQUAL( a.GetEnd().x, 1000000 );
    BOOST_CHECK_EQUAL( a.GetEnd().y, 10000 );
    BOOST_CHECK_EQUAL( b.GetStart().x, 2000000 );
    BOOST_CHECK_EQUAL( b.GetStart().y, 20000 );
}


// A real corner should still extend the segments to their sharp crossing, not the midpoint.
BOOST_AUTO_TEST_CASE( RealCornerExtendsToIntersection )
{
    PCB_SHAPE a( nullptr, SHAPE_T::SEGMENT );
    a.SetStart( VECTOR2I( 0, 0 ) );
    a.SetEnd( VECTOR2I( 999000, 0 ) ); // horizontal, short of the corner

    PCB_SHAPE b( nullptr, SHAPE_T::SEGMENT );
    b.SetStart( VECTOR2I( 1000000, 1000 ) ); // vertical, short of the corner
    b.SetEnd( VECTOR2I( 1000000, 1000000 ) );

    std::vector<PCB_SHAPE*> shapes{ &a, &b };
    ConnectBoardShapes( shapes, CHAINING );

    // The two lines cross at (1000000, 0), not at the midpoint.
    BOOST_CHECK( a.GetEnd() == b.GetStart() );
    BOOST_CHECK_EQUAL( a.GetEnd().x, 1000000 );
    BOOST_CHECK_EQUAL( a.GetEnd().y, 0 );
}


// Right at the cap: just under 0.01 mm welds, just over is left alone.
BOOST_AUTO_TEST_CASE( WeldCapBoundary )
{
    {
        PCB_SHAPE a( nullptr, SHAPE_T::SEGMENT );
        a.SetStart( VECTOR2I( 0, 0 ) );
        a.SetEnd( VECTOR2I( 1000000, 0 ) );

        PCB_SHAPE b( nullptr, SHAPE_T::SEGMENT );
        b.SetStart( VECTOR2I( 1009000, 0 ) ); // 9 um gap, under the 10 um cap
        b.SetEnd( VECTOR2I( 2009000, 0 ) );

        std::vector<PCB_SHAPE*> shapes{ &a, &b };
        ConnectBoardShapes( shapes, CHAINING );

        BOOST_CHECK( a.GetEnd() == b.GetStart() );
    }

    {
        PCB_SHAPE a( nullptr, SHAPE_T::SEGMENT );
        a.SetStart( VECTOR2I( 0, 0 ) );
        a.SetEnd( VECTOR2I( 1000000, 0 ) );

        PCB_SHAPE b( nullptr, SHAPE_T::SEGMENT );
        b.SetStart( VECTOR2I( 1011000, 0 ) ); // 11 um gap, over the 10 um cap
        b.SetEnd( VECTOR2I( 2011000, 0 ) );

        std::vector<PCB_SHAPE*> shapes{ &a, &b };
        ConnectBoardShapes( shapes, CHAINING );

        BOOST_CHECK_EQUAL( a.GetEnd().x, 1000000 );
        BOOST_CHECK_EQUAL( b.GetStart().x, 1011000 );
    }
}


// The result depends on the shapes and their order in the list, not on where each lies in memory (#1346).  The three
// are a corner of the board in qa/data's USB meter EasyEDA file: its bottom edge, its corner arc and a sliver between.
BOOST_AUTO_TEST_CASE( ResultDoesNotDependOnAddresses )
{
    // Where in the storage each of edge, corner and sliver is put
    const int placings[][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };

    std::vector<std::vector<VECTOR2I>> results;

    for( const int* placing : placings )
    {
        std::vector<PCB_SHAPE> storage( 3, PCB_SHAPE( nullptr, SHAPE_T::SEGMENT ) );

        PCB_SHAPE& edge = storage[placing[0]];
        edge.SetStart( VECTOR2I( 132504800, 115909300 ) );
        edge.SetEnd( VECTOR2I( 169703900, 115909300 ) );

        PCB_SHAPE& corner = storage[placing[1]];
        corner.SetShape( SHAPE_T::ARC );
        corner.SetArcGeometry( VECTOR2I( 173180000, 112358800 ), VECTOR2I( 172138472, 114873272 ),
                               VECTOR2I( 169624000, 115914800 ) );

        PCB_SHAPE& sliver = storage[placing[2]];
        sliver.SetShape( SHAPE_T::ARC );
        sliver.SetArcGeometry( VECTOR2I( 169703900, 115909300 ), VECTOR2I( 169709635, 115910448 ),
                               VECTOR2I( 169714500, 115913700 ) );

        std::vector<PCB_SHAPE*> shapes{ &edge, &corner, &sliver };
        ConnectBoardShapes( shapes, 1500000 );

        std::vector<VECTOR2I> ends;

        for( const PCB_SHAPE* shape : shapes )
        {
            ends.push_back( shape->GetStart() );
            ends.push_back( shape->GetEnd() );
        }

        results.push_back( ends );
    }

    for( const std::vector<VECTOR2I>& result : results )
    {
        for( size_t i = 0; i < result.size(); i++ )
            BOOST_CHECK_EQUAL( result[i], results.front()[i] );

        // The edge and the sliver meet in the file, and stay joined
        BOOST_CHECK_EQUAL( result[1], result[4] );
    }
}


BOOST_AUTO_TEST_SUITE_END()

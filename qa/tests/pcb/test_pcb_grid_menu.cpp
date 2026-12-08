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

#include <boost/test/unit_test.hpp>

#include <tools/pcb_grid_menu.h>


BOOST_AUTO_TEST_SUITE( PcbGridMenu )

BOOST_AUTO_TEST_CASE( TheListIsAltiumsSevenMilAndSevenMillimeterSteps )
{
    const std::vector<double>& steps = AltiumGridStepsMillimeters();

    BOOST_REQUIRE_EQUAL( steps.size(), 14u );
    BOOST_CHECK_EQUAL( ALTIUM_MIL_GRID_STEP_COUNT, 7 );

    // 1, 5, 10, 20, 25, 50 and 100 mil
    const double mils[] = { 1, 5, 10, 20, 25, 50, 100 };

    for( int i = 0; i < 7; ++i )
        BOOST_CHECK_CLOSE( steps[i], mils[i] * 0.0254, 0.001 );

    // 0.025 to 2.5 mm
    BOOST_CHECK_CLOSE( steps[7], 0.025, 0.001 );
    BOOST_CHECK_CLOSE( steps[13], 2.5, 0.001 );
}


BOOST_AUTO_TEST_CASE( AStepIsRecognizedByItsSize )
{
    BOOST_CHECK_EQUAL( AltiumGridStepIndex( 2.54 ), 6 );    // 100 mil
    BOOST_CHECK_EQUAL( AltiumGridStepIndex( 0.5 ), 11 );    // 0.5 mm
    BOOST_CHECK_EQUAL( AltiumGridStepIndex( 0.0254 ), 0 );  // 1 mil
    BOOST_CHECK_EQUAL( AltiumGridStepIndex( 25.4 ), -1 );   // 1000 mil is not in Altium's list
    BOOST_CHECK_EQUAL( AltiumGridStepIndex( 0.0508 ), -1 ); // nor is 2 mil
}

BOOST_AUTO_TEST_SUITE_END()

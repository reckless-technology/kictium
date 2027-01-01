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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>

#include <transline_calculations/coax.h>
#include <transline_calculations/coplanar.h>
#include <transline_calculations/coupled_microstrip.h>
#include <transline_calculations/coupled_stripline.h>
#include <transline_calculations/microstrip.h>
#include <transline_calculations/rectwaveguide.h>
#include <transline_calculations/stripline.h>
#include <transline_calculations/twistedpair.h>
#include <transline_calculations/units.h>
#include <transline_calculations/units_scales.h>


namespace TC = TRANSLINE_CALCULATIONS;
using TCP = TRANSLINE_PARAMETERS;


BOOST_AUTO_TEST_SUITE( TranslineSmallestSize )


/**
 * Synthesis must not call a width, gap or diameter good which is too small to be made (#1249), for any kind of line.
 */
BOOST_AUTO_TEST_CASE( NoSizeBelowAMicrometerIsGood )
{
    auto check = []( TRANSLINE_CALCULATION_BASE& aCalc, const std::vector<TCP>& aSizes, const char* aName )
    {
        for( TCP size : aSizes )
            aCalc.SetParameter( size, 0.5 * TC::UNIT_MICRON );

        auto& results = aCalc.GetSynthesisResults();

        for( TCP size : aSizes )
        {
            BOOST_TEST_CONTEXT( aName << ", parameter " << static_cast<int>( size ) )
            {
                BOOST_CHECK( results.at( size ).second == TRANSLINE_STATUS::TS_ERROR );
            }
        }
    };

    COAX               coax;
    COPLANAR           coplanar;
    COUPLED_MICROSTRIP coupledMicrostrip;
    COUPLED_STRIPLINE  coupledStripline;
    MICROSTRIP         microstrip;
    RECTWAVEGUIDE      rectwaveguide;
    STRIPLINE          stripline;
    TWISTEDPAIR        twistedpair;

    check( coax, { TCP::PHYS_DIAM_IN, TCP::PHYS_DIAM_OUT }, "coax" );
    check( coplanar, { TCP::PHYS_WIDTH, TCP::PHYS_S }, "coplanar" );
    check( coupledMicrostrip, { TCP::PHYS_WIDTH, TCP::PHYS_S }, "coupled microstrip" );
    check( coupledStripline, { TCP::PHYS_WIDTH, TCP::PHYS_S }, "coupled stripline" );
    check( microstrip, { TCP::PHYS_WIDTH }, "microstrip" );
    check( rectwaveguide, { TCP::PHYS_WIDTH, TCP::PHYS_S }, "rectangular waveguide" );
    check( stripline, { TCP::PHYS_WIDTH }, "stripline" );
    check( twistedpair, { TCP::PHYS_DIAM_IN, TCP::PHYS_DIAM_OUT }, "twisted pair" );
}


/**
 * A size which can be made is still good.
 */
BOOST_AUTO_TEST_CASE( ASizeOfAMicrometerIsGood )
{
    MICROSTRIP microstrip;
    microstrip.SetParameter( TCP::PHYS_WIDTH, 1.0 * TC::UNIT_MICRON );

    BOOST_CHECK( microstrip.GetSynthesisResults().at( TCP::PHYS_WIDTH ).second == TRANSLINE_STATUS::OK );
}


BOOST_AUTO_TEST_SUITE_END()

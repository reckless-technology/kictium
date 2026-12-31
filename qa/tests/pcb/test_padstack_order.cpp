/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU
 * General Public License as published by the Free Software Foundation, version 3 of the License.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even
 * the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not,
 * see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// Equality of padstacks, which the footprint comparisons and the via stitcher ask for

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_shape.h>


namespace
{
constexpr int MILLIMETER = 1000000;
} // namespace


BOOST_AUTO_TEST_SUITE( PadstackOrder )


// A custom padstack which inherits an inner layer differs from one which overrides it, asked either way round
BOOST_AUTO_TEST_CASE( CustomModeComparesInheritedLayers )
{
    BOARD     board;
    FOOTPRINT footprint( &board );
    PAD       inherits( &footprint );

    inherits.SetAttribute( PAD_ATTRIB::PTH );
    inherits.SetLayerSet( PAD::PTHMask() );
    inherits.SetShape( F_Cu, PAD_SHAPE::CIRCLE );
    inherits.SetSize( F_Cu, VECTOR2I( 2 * MILLIMETER, 2 * MILLIMETER ) );
    inherits.Padstack().SetMode( PADSTACK::MODE::CUSTOM );

    PAD overrides( inherits );
    overrides.SetSize( In1_Cu, VECTOR2I( MILLIMETER, MILLIMETER ) );

    BOOST_REQUIRE_EQUAL( inherits.GetSize( In1_Cu ).x, 2 * MILLIMETER );
    BOOST_REQUIRE_EQUAL( overrides.GetSize( In1_Cu ).x, MILLIMETER );

    BOOST_CHECK( inherits.Padstack() != overrides.Padstack() );
    BOOST_CHECK( overrides.Padstack() != inherits.Padstack() );
}


// A spoke template differs from the same segment drawn in copper, since the template shapes thermal spokes
BOOST_AUTO_TEST_CASE( SpokeTemplateDiffersFromCopper )
{
    BOARD     board;
    FOOTPRINT footprint( &board );
    PAD       copper( &footprint );
    PAD       spoke( &footprint );

    for( PAD* pad : { &copper, &spoke } )
    {
        PCB_SHAPE* segment = new PCB_SHAPE( nullptr, SHAPE_T::SEGMENT );
        segment->SetStart( VECTOR2I( 0, 0 ) );
        segment->SetEnd( VECTOR2I( MILLIMETER, 0 ) );
        segment->SetIsProxyItem( pad == &spoke );
        segment->SetWidth( MILLIMETER / 5 );

        pad->SetShape( F_Cu, PAD_SHAPE::CUSTOM );
        pad->AddPrimitive( F_Cu, segment );
    }

    BOOST_CHECK( copper.Padstack() != spoke.Padstack() );
}


BOOST_AUTO_TEST_SUITE_END()

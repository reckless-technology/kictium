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

#include <board.h>
#include <tools/pcb_control.h>
#include <zone.h>


BOOST_AUTO_TEST_SUITE( PcbControlZoneNames )


/// Zones pasted together are added to the board only after all are named, and still get names of their own (#1298)
BOOST_AUTO_TEST_CASE( ZonesPastedTogetherGetNamesOfTheirOwn )
{
    BOARD board;
    ZONE* existing = new ZONE( &board );
    existing->SetZoneName( wxS( "A" ) );
    board.Add( existing );

    ZONE first( &board );
    first.SetZoneName( wxS( "A" ) );
    ZONE second( &board );
    second.SetZoneName( wxS( "A" ) );
    ZONE unnamed( &board );

    PCB_CONTROL::NameNewZones( board, { &first, &second, &unnamed } );

    BOOST_CHECK( first.GetZoneName() != wxS( "A" ) );
    BOOST_CHECK( second.GetZoneName() != wxS( "A" ) );
    BOOST_CHECK_MESSAGE( first.GetZoneName() != second.GetZoneName(), "both are " << first.GetZoneName() );
    BOOST_CHECK( unnamed.GetZoneName().IsEmpty() );
}


BOOST_AUTO_TEST_SUITE_END()

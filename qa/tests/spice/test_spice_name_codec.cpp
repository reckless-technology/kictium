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

#include <sim/spice_name_codec.h>


BOOST_AUTO_TEST_SUITE( SpiceNameCodec )


BOOST_AUTO_TEST_CASE( NamesGoInAsciiAndComeBack )
{
    // Omega, then a letter outside the basic plane
    const std::string name = "v(/\xce\xa9_1,\xf0\x9d\x9b\x80)";
    const std::string encoded = SPICE_NAME_CODEC::Encode( name );

    BOOST_CHECK_EQUAL( encoded, "v(/__u3a9__1,__u1d6c0_)" );
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( encoded ), name );

    // ngspice's own names, and one which only looks like an encoded one, are left as they are
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( "__u41_ __u3a9 __u" ), "__u41_ __u3a9 __u" );
}


BOOST_AUTO_TEST_CASE( FileNamesAndTheMicroSignAreLeftAlone )
{
    const std::string include = ".include \"\xce\xa9.lib\"";
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCircuitLine( include ), include );

    const std::string source = "source \xce\xa9.cir";
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCommand( source ), source );

    // The quoted value of a parameter is a file name; 1 micro farad is ngspice's to read
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCircuitLine( "A1 \xce\xa9 m1 file=\"\xce\xa9.txt\" c=1\xc2\xb5" ),
                       "A1 __u3a9_ m1 file=\"\xce\xa9.txt\" c=1\xc2\xb5" );
}


BOOST_AUTO_TEST_SUITE_END()

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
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

#include <boost/test/unit_test.hpp>

#include <fstream>
#include <memory>
#include <string>

#include <netlist_reader/pcb_netlist.h>
#include <netlist_reader/netlist_reader.h>
#include <ki_exception.h>
#include <qa_utils/file_utils.h>


namespace
{

const char* const NETLIST_TEXT = R"net((export (version "E")
  (design
    (source "/tmp/small.kicad_sch")
    (date "2026-01-01")
    (tool "Eeschema"))
  (components
    (comp (ref "R1")
      (value "10k")
      (footprint "Resistor_SMD:R_0603_1608Metric")
      (libsource (lib "Device") (part "R") (description "Resistor"))
      (sheetpath (names "/") (tstamps "/"))
      (tstamps "00000000-0000-0000-0000-000000000001"))
    (comp (ref "R2")
      (value "100k")
      (footprint "Resistor_SMD:R_0603_1608Metric")
      (tstamps "00000000-0000-0000-0000-000000000002")))
  (libparts
    (libpart (lib "Device") (part "R")
      (footprints
        (fp "R_*"))
      (pins
        (pin (num "1") (name "~") (type "passive")))))
  (libraries
    (library (logical "Device")
      (uri "Device.kicad_sym")))
  (nets
    (net (code "1") (name "GND")
      (node (ref "R1") (pin "1") (pintype "passive"))
      (node (ref "R2") (pin "1") (pintype "passive")))))
)net";


// The number of parts read, or an IO_ERROR
unsigned readNetlist( const std::string& aPath )
{
    NETLIST                         netlist;
    std::unique_ptr<NETLIST_READER> reader(
            NETLIST_READER::GetNetlistReader( &netlist, wxString::FromUTF8( aPath ), wxEmptyString ) );

    if( !reader )
        THROW_IO_ERROR( wxS( "not a netlist" ) );

    reader->LoadNetlist();
    return netlist.GetCount();
}

} // namespace


BOOST_AUTO_TEST_SUITE( NetlistTruncated )


// A netlist cut off anywhere is refused: one read in part would take parts off the board
BOOST_AUTO_TEST_CASE( CutNetlistIsRefused )
{
    KI_TEST::SCOPED_TEMP_DIR directory( wxS( "netlist_cut" ) );
    const std::string        path = ( directory.Path() / "cut.net" ).string();
    const std::string        text( NETLIST_TEXT );
    const size_t             last = text.rfind( ')' );
    size_t                   accepted = 0;

    for( size_t length = 0; length <= last; ++length )
    {
        std::ofstream( path, std::ios::binary | std::ios::trunc ) << text.substr( 0, length );

        BOOST_TEST_CONTEXT( "cut to " << length << " bytes" )
        {
            try
            {
                readNetlist( path );
                ++accepted;
            }
            catch( const IO_ERROR& )
            {
            }
        }
    }

    BOOST_CHECK_MESSAGE( accepted == 0, accepted << " cut files were accepted" );

    std::ofstream( path, std::ios::binary | std::ios::trunc ) << text;
    BOOST_CHECK_EQUAL( readNetlist( path ), 2u );
}


BOOST_AUTO_TEST_SUITE_END()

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

// A board, a footprint and design rules as KiCad 11.0.0-rc1 saved them (qa/data/pcb/kicad11) open, and saving the
// board and the footprint again changes nothing but the program's own version (#1117).

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_file_utils.h>

#include <board.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_parser.h>
#include <footprint.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <qa_utils/file_utils.h>

#include <wx/ffile.h>
#include <wx/filefn.h>


namespace
{

wxString fixtureDir()
{
    return wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() ) + wxS( "kicad11/" );
}


wxString readFile( const wxString& aPath )
{
    wxFFile  file( aPath, wxS( "rb" ) );
    wxString content;

    BOOST_REQUIRE_MESSAGE( file.IsOpened() && file.ReadAll( &content, wxConvUTF8 ), "cannot read " << aPath );

    return content;
}


// The file without the line that names the program version which wrote it, and without the '\r' which the lines of a
// checkout on Windows may end in
wxString contentOf( const wxString& aPath )
{
    wxString result;

    for( wxString& line : wxSplit( readFile( aPath ), '\n', '\0' ) )
    {
        if( line.EndsWith( wxS( "\r" ) ) )
            line.RemoveLast();

        if( !line.Contains( wxS( "(generator_version " ) ) )
            result << line << '\n';
    }

    return result;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PcbKicad11 )


BOOST_AUTO_TEST_CASE( BoardOpensAndSavesUnchanged )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_kicad11_pcb" ) );
    const wxString           source = fixtureDir() + wxS( "kicad11.kicad_pcb" );
    const wxString           saved = wxString::FromUTF8( ( dir.Path() / "kicad11.kicad_pcb" ).string() );
    PCB_IO_KICAD_SEXPR       io;
    std::unique_ptr<BOARD>   board = io.LoadBoard( source, nullptr );

    BOOST_REQUIRE( board );
    BOOST_CHECK_EQUAL( board->Footprints().size(), 1 );
    BOOST_CHECK_EQUAL( board->Tracks().size(), 3 );
    BOOST_CHECK_EQUAL( board->Zones().size(), 1 );

    io.SaveBoard( saved, *board );

    BOOST_CHECK_EQUAL( contentOf( saved ), contentOf( source ) );
}


BOOST_AUTO_TEST_CASE( FootprintOpensAndSavesUnchanged )
{
    KI_TEST::SCOPED_TEMP_DIR   dir( wxS( "qa_kicad11_fp" ) );
    const wxString             library = fixtureDir() + wxS( "kicad11.pretty" );
    const wxString             saved = wxString::FromUTF8( ( dir.Path() / "saved.pretty" ).string() );
    PCB_IO_KICAD_SEXPR         io;
    std::unique_ptr<FOOTPRINT> footprint( io.FootprintLoad( library, wxS( "R_0805" ), true ) );

    BOOST_REQUIRE( footprint );

    io.CreateLibrary( saved );
    io.FootprintSave( saved, footprint.get() );

    BOOST_CHECK_EQUAL( contentOf( saved + wxS( "/R_0805.kicad_mod" ) ),
                       contentOf( library + wxS( "/R_0805.kicad_mod" ) ) );
}


BOOST_AUTO_TEST_CASE( DesignRulesParse )
{
    std::vector<std::shared_ptr<DRC_RULE>> rules;
    DRC_RULES_PARSER parser( readFile( fixtureDir() + wxS( "kicad11.kicad_dru" ) ), wxS( "kicad11.kicad_dru" ) );

    BOOST_CHECK_NO_THROW( parser.Parse( rules, nullptr ) );
    BOOST_CHECK_EQUAL( rules.size(), 3 );
}


BOOST_AUTO_TEST_SUITE_END()

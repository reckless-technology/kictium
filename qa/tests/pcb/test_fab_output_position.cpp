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
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

/**
 * What the footprint position file says.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <wx/tokenzr.h>

#include <board.h>
#include <footprint.h>
#include <exporters/place_file_exporter.h>

BOOST_AUTO_TEST_SUITE( FabOutputPosition )


static FOOTPRINT* addPart( BOARD& aBoard, const wxString& aReference, PCB_LAYER_ID aLayer, double aDegrees )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetReference( aReference );
    footprint->SetValue( wxT( "10k" ) );
    aBoard.Add( footprint );
    footprint->SetLayerAndFlip( aLayer );
    footprint->SetOrientation( EDA_ANGLE( aDegrees, DEGREES_T ) );
    return footprint;
}


static std::string positions( BOARD& aBoard, bool aCsv, bool aNegateBottomX )
{
    PLACE_FILE_EXPORTER exporter( &aBoard, true, false, false, false, false, true, true, aCsv, false, aNegateBottomX );
    return exporter.GenPositionData();
}


/// The rotation column of the row for a reference, from either format
static double rotationOf( const std::string& aText, const wxString& aReference )
{
    wxString text = wxString::FromUTF8( aText );
    text.Replace( wxT( "," ), wxT( " " ) );
    text.Replace( wxT( "\"" ), wxT( " " ) );

    for( const wxString& line : wxSplit( text, '\n' ) )
    {
        const wxArrayString row = wxStringTokenize( line, wxT( " " ), wxTOKEN_STRTOK );

        if( row.size() > 2 && row[0] == aReference )
        {
            double rotation = 0.0;
            BOOST_REQUIRE( row[row.size() - 2].ToCDouble( &rotation ) );
            return rotation;
        }
    }

    BOOST_FAIL( "no row for " << aReference );
    return 0.0;
}


BOOST_AUTO_TEST_CASE( FlippedBottomCoordinatesComeWithFlippedRotations )
{
    BOARD board;
    addPart( board, wxT( "R1" ), F_Cu, 45.0 );
    addPart( board, wxT( "R2" ), B_Cu, 45.0 );
    addPart( board, wxT( "R3" ), B_Cu, -45.0 );

    for( bool csv : { false, true } )
    {
        const std::string plain = positions( board, csv, false );
        BOOST_CHECK_EQUAL( rotationOf( plain, wxT( "R2" ) ), 45.0 );

        // Seen mirrored about the Y axis, a part at an angle a is at 180 - a
        const std::string flipped = positions( board, csv, true );
        BOOST_CHECK_EQUAL( rotationOf( flipped, wxT( "R1" ) ), 45.0 );
        BOOST_CHECK_EQUAL( rotationOf( flipped, wxT( "R2" ) ), 135.0 );
        BOOST_CHECK_EQUAL( rotationOf( flipped, wxT( "R3" ) ), -135.0 );
    }
}


BOOST_AUTO_TEST_CASE( FieldTextCannotBreakARowOrAColumn )
{
    BOARD      board;
    FOOTPRINT* footprint = addPart( board, wxT( "R1" ), F_Cu, 0.0 );
    footprint->SetValue( wxT( "1\"\tpin\r\nheader" ) );

    // A CSV quote is doubled inside its quoted field; tabs and line breaks become spaces in both formats
    const std::string csv = positions( board, true, false );
    BOOST_CHECK_MESSAGE( csv.find( "\n\"R1\",\"1\"\" pin header\",\"\"," ) != std::string::npos, csv );

    const std::string text = positions( board, false, false );
    BOOST_CHECK_MESSAGE( text.find( "\nR1        1\"_pin_header  " ) != std::string::npos, text );
}


BOOST_AUTO_TEST_SUITE_END()

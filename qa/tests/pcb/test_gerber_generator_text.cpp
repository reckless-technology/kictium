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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <build_version.h>
#include <pcbplot.h>
#include <plotters/plotter_gerber.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <string>


BOOST_AUTO_TEST_SUITE( GerberGeneratorText )


// A Gerber file says which program wrote it. A Kictium build names itself, and keeps the KiCad token in the version so
// a tool that looks for "KiCad" still finds it.
BOOST_AUTO_TEST_CASE( GerberHeaderNamesTheGenerator )
{
    BOARD board;

    GERBER_PLOTTER plotter;
    wxString       gbrPath = wxFileName::CreateTempFileName( wxT( "kictium_generator" ) );
    BOOST_REQUIRE( !gbrPath.IsEmpty() );
    BOOST_REQUIRE( plotter.OpenFile( gbrPath ) );

    plotter.UseX2format( true );
    plotter.SetViewport( VECTOR2I( 0, 0 ), pcbIUScale.IU_PER_MILS / 10, 1.0, false );
    AddGerberX2Header( &plotter, &board, false );
    BOOST_REQUIRE( plotter.StartPlot( wxT( "1" ) ) );
    BOOST_REQUIRE( plotter.EndPlot() );

    wxFFile file( gbrPath, wxT( "rb" ) );
    BOOST_REQUIRE( file.IsOpened() );
    std::string buffer( static_cast<size_t>( file.Length() ), '\0' );
    BOOST_REQUIRE_EQUAL( file.Read( buffer.data(), buffer.size() ), buffer.size() );
    file.Close();
    wxRemoveFile( gbrPath );

    const std::string expectedAttribute = "%TF.GenerationSoftware," + GetProductName().ToStdString() + ",Pcbnew,"
                                          + GetGeneratorVersion().ToStdString();
    BOOST_CHECK_MESSAGE( buffer.find( expectedAttribute ) != std::string::npos, buffer );
    BOOST_CHECK_MESSAGE( buffer.find( "G04 Created by " + GetProductName().ToStdString() ) != std::string::npos,
                         buffer );

    BOOST_CHECK_MESSAGE( buffer.find( "%TF.GenerationSoftware,Kictium,Pcbnew," ) != std::string::npos, buffer );
    BOOST_CHECK_MESSAGE( buffer.find( "(based on KiCad " ) != std::string::npos, buffer );
    BOOST_CHECK_MESSAGE( buffer.find( "KiCad" ) != std::string::npos, buffer );
}


BOOST_AUTO_TEST_SUITE_END()

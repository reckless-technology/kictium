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
 * Plot and read back fabrication files, and load design rules from text, for tests that check what is in the file.
 */

#ifndef QA_PCB_FAB_OUTPUT_TEST_UTILS_H
#define QA_PCB_FAB_OUTPUT_TEST_UTILS_H

#include <algorithm>
#include <map>
#include <memory>
#include <regex>
#include <string>
#include <vector>

#include <boost/algorithm/string/replace.hpp>
#include <boost/test/unit_test.hpp>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <pcb_plot_params.h>
#include <pcbplot.h>
#include <plotters/plotter.h>

namespace FAB_TEST
{
/// Read a whole file, which has to exist, and remove it. On Windows the plotters and the Excellon writer end their lines
/// with CRLF, which is returned as LF, so that a test reads the same text on every platform
inline std::string ReadAndRemove( const wxString& aPath )
{
    std::string text;

    {
        wxFFile file( aPath, wxT( "rb" ) );
        BOOST_REQUIRE( file.IsOpened() );
        text.resize( static_cast<size_t>( file.Length() ) );
        BOOST_REQUIRE_EQUAL( file.Read( text.data(), text.size() ), text.size() );
    }

    boost::replace_all( text, "\r\n", "\n" );
    wxRemoveFile( aPath );
    return text;
}


/// Give the board a rule engine loaded with these rules, as the editor would from the project's rule file
inline void LoadRules( BOARD& aBoard, const std::string& aRules )
{
    wxString path = wxFileName::CreateTempFileName( wxT( "kicad_fab_rules" ) );

    {
        wxFFile file( path, wxT( "wb" ) );
        BOOST_REQUIRE( file.IsOpened() );
        BOOST_REQUIRE( file.Write( wxString::FromUTF8( "(version 1)\n" + aRules ) ) );
    }

    BOARD_DESIGN_SETTINGS&      bds = aBoard.GetDesignSettings();
    std::shared_ptr<DRC_ENGINE> engine = std::make_shared<DRC_ENGINE>( &aBoard, &bds );
    engine->InitEngine( wxFileName( path ) );
    bds.m_DRCEngine = engine;
    wxRemoveFile( path );
}


/// Plot one layer to a Gerber file, as File > Plot does, and return its text; without aperture macros unless asked
inline std::string PlotGerber( BOARD& aBoard, PCB_LAYER_ID aLayer, bool aUseMacros = false )
{
    PCB_PLOT_PARAMS options;
    options.SetFormat( PLOT_FORMAT::GERBER );
    options.SetUseGerberX2format( true );
    options.SetDisableGerberMacros( !aUseMacros );

    wxString path = wxFileName::CreateTempFileName( wxT( "kicad_fab_gerber" ) );

    std::unique_ptr<PLOTTER> plotter(
            StartPlotBoard( &aBoard, &options, aLayer, wxT( "layer" ), path, wxEmptyString, wxEmptyString ) );
    BOOST_REQUIRE( plotter );
    PlotOneBoardLayer( &aBoard, plotter.get(), aLayer, options, true );
    BOOST_REQUIRE( plotter->EndPlot() );
    plotter.reset();

    return ReadAndRemove( path );
}


/// What a Gerber file draws: all lengths in mm
struct GERBER_CONTENT
{
    std::vector<double> m_strokeWidths; ///< aperture diameter of each drawn line or arc
    std::vector<double> m_flashSizes;   ///< aperture diameter of each flashed circle
    double              m_regionMinX = 1e9, m_regionMaxX = -1e9;
    double              m_regionMinY = 1e9, m_regionMaxY = -1e9;

    double RegionWidth() const { return m_regionMaxX - m_regionMinX; }
    double RegionHeight() const { return m_regionMaxY - m_regionMinY; }
};


/// Read the circle apertures, lines, flashes and region extents out of a Gerber file in mm with 4.6 coordinates
inline GERBER_CONTENT ReadGerber( const std::string& aText )
{
    GERBER_CONTENT                content;
    std::map<std::string, double> circles;

    const std::regex aperture( R"(^%ADD(\d+)C,([0-9.]+).*\*%)" );
    const std::regex select( R"(^D(\d\d+)\*)" );
    const std::regex draw( R"(^(?:G0[123])?X(-?\d+)Y(-?\d+)(?:I-?\d+J-?\d+)?D0([123])\*)" );

    BOOST_CHECK( aText.find( "%FSLAX46Y46*%" ) != std::string::npos );
    BOOST_CHECK( aText.find( "%MOMM*%" ) != std::string::npos );

    std::string current;
    bool        inRegion = false;
    size_t      start = 0;

    while( start < aText.size() )
    {
        size_t      end = aText.find( '\n', start );
        std::string line = aText.substr( start, end == std::string::npos ? std::string::npos : end - start );
        start = end == std::string::npos ? aText.size() : end + 1;

        std::smatch match;

        if( std::regex_search( line, match, aperture ) )
        {
            circles[match[1]] = std::stod( match[2] );
        }
        else if( line == "G36*" || line == "G37*" )
        {
            inRegion = line == "G36*";
        }
        else if( std::regex_search( line, match, select ) )
        {
            current = match[1];
        }
        else if( std::regex_search( line, match, draw ) )
        {
            const double x = std::stod( match[1] ) / 1e6;
            const double y = std::stod( match[2] ) / 1e6;

            if( inRegion )
            {
                content.m_regionMinX = std::min( content.m_regionMinX, x );
                content.m_regionMaxX = std::max( content.m_regionMaxX, x );
                content.m_regionMinY = std::min( content.m_regionMinY, y );
                content.m_regionMaxY = std::max( content.m_regionMaxY, y );
            }
            else if( match[3] == "1" && circles.count( current ) )
            {
                content.m_strokeWidths.push_back( circles[current] );
            }
            else if( match[3] == "3" && circles.count( current ) )
            {
                content.m_flashSizes.push_back( circles[current] );
            }
        }
    }

    return content;
}
} // namespace FAB_TEST

#endif // QA_PCB_FAB_OUTPUT_TEST_UTILS_H

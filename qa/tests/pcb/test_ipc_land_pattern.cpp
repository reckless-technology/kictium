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

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include <pcb_utils/board_file_utils.h>

#include <footprint.h>
#include <layer_ids.h>
#include <pad.h>
#include <padstack.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_shape.h>

#include <ipc_land_pattern/ipc_footprint_builder.h>
#include <ipc_land_pattern/ipc_land_pattern.h>
#include <ipc_land_pattern/ipc_wizard_model.h>

using namespace IPC7351;

// The IPC Compliant Footprint Wizard's land patterns (#303, piece 2). The reference is KiCad's official footprint
// library, which kicad-footprint-generator made from the same IPC-7351B model at the nominal density level: copies of
// the footprints that are compared are in qa/data/pcb/ipc_land_patterns (see its README for the licence). The
// packages are built from their datasheet or JEDEC dimensions, the ones in that generator's data files, and the tests
// say how far each pad is from the library's.

namespace
{

/// How close a pad has to be to the library's, in millimeters
constexpr double PAD_TOLERANCE = 0.01;

std::unique_ptr<FOOTPRINT> loadFixture( const std::string& aName )
{
    PCB_IO_KICAD_SEXPR io;
    wxString           name;

    return std::unique_ptr<FOOTPRINT>( io.ImportFootprint(
            wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "ipc_land_patterns/" + aName + ".kicad_mod" ),
            name ) );
}


double mm( int aInternalUnits )
{
    return aInternalUnits / 1e6;
}


/// The worst difference seen over every comparison of the test run, for the report
double g_worstPadDifference = 0.0;


struct PAD_DIFFERENCE
{
    double m_position = 0.0;
    double m_size = 0.0;
    int    m_compared = 0;
    int    m_missing = 0;
};


/// Compare the numbered pads of two footprints by number: the largest difference in position and in size
PAD_DIFFERENCE comparePads( const FOOTPRINT& aLibrary, const FOOTPRINT& aMade )
{
    PAD_DIFFERENCE                 difference;
    std::map<wxString, const PAD*> made;

    for( const PAD* pad : aMade.Pads() )
    {
        if( !pad->GetNumber().IsEmpty() )
            made[pad->GetNumber()] = pad;
    }

    for( const PAD* library : aLibrary.Pads() )
    {
        if( library->GetNumber().IsEmpty() )
            continue;

        auto found = made.find( library->GetNumber() );

        if( found == made.end() )
        {
            ++difference.m_missing;
            continue;
        }

        const PAD*     pad = found->second;
        const VECTOR2I size = pad->GetSize( PADSTACK::ALL_LAYERS );
        const VECTOR2I librarySize = library->GetSize( PADSTACK::ALL_LAYERS );

        difference.m_position =
                std::max( { difference.m_position, std::abs( mm( pad->GetPosition().x - library->GetPosition().x ) ),
                            std::abs( mm( pad->GetPosition().y - library->GetPosition().y ) ) } );
        difference.m_size = std::max( { difference.m_size, std::abs( mm( size.x - librarySize.x ) ),
                                        std::abs( mm( size.y - librarySize.y ) ) } );
        ++difference.m_compared;
    }

    return difference;
}


std::unique_ptr<FOOTPRINT> makeFootprint( const LAND_PATTERN& aPattern )
{
    auto footprint = std::make_unique<FOOTPRINT>( nullptr );

    footprint->SetFPID( LIB_ID( wxEmptyString, wxString::FromUTF8( aPattern.m_name ) ) );
    PopulateFootprintFromLandPattern( *footprint, aPattern );
    return footprint;
}


BOX2I courtyardOf( FOOTPRINT& aFootprint )
{
    aFootprint.BuildCourtyardCaches();
    return aFootprint.GetCourtyard( F_CrtYd ).BBox();
}


CHIP_SPEC chipSpec( char aPrefix, const std::string& aImperial )
{
    for( const CHIP_SIZE& size : ChipSizes( aPrefix ) )
    {
        if( aImperial == size.m_imperial )
        {
            CHIP_SPEC spec;

            spec.m_prefix = std::string( 1, aPrefix );
            spec.m_imperialCode = size.m_imperial;
            spec.m_metricCode = size.m_metric;
            spec.m_bodyLength = size.m_bodyLength;
            spec.m_bodyWidth = size.m_bodyWidth;
            spec.m_terminalLength = size.m_terminalLength;
            return spec;
        }
    }

    BOOST_FAIL( "no chip size " << aImperial );
    return {};
}


/// JEDEC MS-012AA, 8 leads: 3.9 mm body, 6.0 mm over the leads (the generator's data file for the library's SOIC-8)
LEADED_SPEC soic8()
{
    return IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::SOIC ).m_leaded;
}


/// JEDEC MS-026, 48 leads, 7 mm body, 9 mm over the leads
LEADED_SPEC lqfp48()
{
    return IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::QFP ).m_leaded;
}


/// A 32-pin 5 mm QFN with a 3.1 mm exposed pad
LEADED_SPEC qfn32()
{
    return IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::QFN ).m_leaded;
}


/// The signal pads of a pattern
std::vector<LAND_PAD> signalPads( const LAND_PATTERN& aPattern )
{
    std::vector<LAND_PAD> pads;

    for( const LAND_PAD& pad : aPattern.m_pads )
    {
        if( pad.m_kind == LAND_PAD::KIND::SIGNAL )
            pads.push_back( pad );
    }

    return pads;
}


/// The distance from an axis-aligned line to a pad's rectangle
double distanceToPad( const LAND_LINE& aLine, const LAND_PAD& aPad )
{
    const double x0 = aPad.m_x - aPad.m_width / 2.0;
    const double x1 = aPad.m_x + aPad.m_width / 2.0;
    const double y0 = aPad.m_y - aPad.m_height / 2.0;
    const double y1 = aPad.m_y + aPad.m_height / 2.0;

    const double lineX0 = std::min( aLine.m_start.m_x, aLine.m_end.m_x );
    const double lineX1 = std::max( aLine.m_start.m_x, aLine.m_end.m_x );
    const double lineY0 = std::min( aLine.m_start.m_y, aLine.m_end.m_y );
    const double lineY1 = std::max( aLine.m_start.m_y, aLine.m_end.m_y );

    const double dx = std::max( { x0 - lineX1, lineX0 - x1, 0.0 } );
    const double dy = std::max( { y0 - lineY1, lineY0 - y1, 0.0 } );

    return std::hypot( dx, dy );
}

} // anonymous namespace


BOOST_AUTO_TEST_SUITE( IpcLandPattern )


BOOST_AUTO_TEST_CASE( RoundingIsToTheGridWithHalvesUp )
{
    BOOST_CHECK_CLOSE( RoundToBase( 2.429, 0.05 ), 2.45, 1e-9 );
    BOOST_CHECK_CLOSE( RoundToBase( 0.974, 0.05 ), 0.95, 1e-9 );
    BOOST_CHECK_CLOSE( RoundToBase( -0.974, 0.05 ), -0.95, 1e-9 );

    // 2.455 / 0.01 is 245.49999999999997 in a double, and the half has to go up all the same
    BOOST_CHECK_CLOSE( RoundToBase( 1.905 + 0.3 + 0.25, 0.01 ), 2.46, 1e-9 );
    BOOST_CHECK_CLOSE( RoundToBase( 0.0, 0.05 ), 0.0, 1e-9 );
}


BOOST_AUTO_TEST_CASE( FilletGoalsGrowFromLeastToMostAndNominalIsTheDefault )
{
    for( LEAD_STYLE style : { LEAD_STYLE::CHIP_SMALL, LEAD_STYLE::CHIP, LEAD_STYLE::GULL_WING_LARGE_PITCH,
                              LEAD_STYLE::GULL_WING_SMALL_PITCH, LEAD_STYLE::FLAT_NO_LEAD } )
    {
        const FILLET_GOALS least = GetFilletGoals( style, DENSITY_LEVEL::LEAST );
        const FILLET_GOALS nominal = GetFilletGoals( style, DENSITY_LEVEL::NOMINAL );
        const FILLET_GOALS most = GetFilletGoals( style, DENSITY_LEVEL::MOST );

        BOOST_CHECK_LT( least.m_toe, nominal.m_toe );
        BOOST_CHECK_LT( nominal.m_toe, most.m_toe );
        BOOST_CHECK_LE( least.m_heel, most.m_heel );
        BOOST_CHECK_LE( least.m_side, most.m_side );
        BOOST_CHECK_LT( least.m_courtyardExcess, nominal.m_courtyardExcess );
        BOOST_CHECK_LT( nominal.m_courtyardExcess, most.m_courtyardExcess );
    }

    // IPC-7351B Table 3-? for a gull wing at a pitch above 0.625: toe 0.35, heel 0.35, side 0.03, courtyard 0.25
    const FILLET_GOALS gull = GetFilletGoals( LEAD_STYLE::GULL_WING_LARGE_PITCH, DENSITY_LEVEL::NOMINAL );

    BOOST_CHECK_CLOSE( gull.m_toe, 0.35, 1e-9 );
    BOOST_CHECK_CLOSE( gull.m_heel, 0.35, 1e-9 );
    BOOST_CHECK_CLOSE( gull.m_side, 0.03, 1e-9 );
    BOOST_CHECK_CLOSE( gull.m_courtyardExcess, 0.25, 1e-9 );

    BOOST_CHECK( IPC_WIZARD_MODEL().m_options.m_density == DENSITY_LEVEL::NOMINAL );

    BOOST_CHECK( GullWingStyleForPitch( 1.27 ) == LEAD_STYLE::GULL_WING_LARGE_PITCH );
    BOOST_CHECK( GullWingStyleForPitch( 0.5 ) == LEAD_STYLE::GULL_WING_SMALL_PITCH );
    BOOST_CHECK( ChipStyleForBodyLength( 1.0 ) == LEAD_STYLE::CHIP_SMALL );
    BOOST_CHECK( ChipStyleForBodyLength( 1.6 ) == LEAD_STYLE::CHIP );
}


BOOST_AUTO_TEST_CASE( TheFilletModelGivesTheWorkedNumbersOfAChip )
{
    // A 0603: L 1.5 to 1.7, W 0.7 to 0.95, T 0.15 to 0.4; worked by hand from the equations of the standard:
    //   Zmax = 1.5 + 2 * 0.35 + sqrt( 0.2^2 + 0.1^2 + 0.05^2 ) = 2.4291, rounded to 2.45
    //   S    = L - 2 T: 0.7 to 1.4, its root-sum-square tolerance sqrt( 0.2^2 + 2 * 0.25^2 ) = 0.4062, so Smax = 1.2531
    //   Gmin = 1.2531 - sqrt( 0.4062^2 + 0.1^2 + 0.05^2 ) = 0.8318, rounded to 0.85
    //   Xmax = 0.7 + sqrt( 0.25^2 + 0.1^2 + 0.05^2 ) = 0.9739, rounded to 0.95
    const LAND_EXTENT extent = CalculateLandExtent(
            LEAD_STYLE::CHIP, DENSITY_LEVEL::NOMINAL, PROCESS_TOLERANCES(), TOLERANCED_VALUE::Range( 1.5, 1.7 ),
            TOLERANCED_VALUE::Range( 0.15, 0.4 ), TOLERANCED_VALUE::Range( 0.7, 0.95 ) );

    BOOST_CHECK_CLOSE( extent.m_zMax, 2.45, 1e-6 );
    BOOST_CHECK_CLOSE( extent.m_gMin, 0.85, 1e-6 );
    BOOST_CHECK_CLOSE( extent.m_xMax, 0.95, 1e-6 );
    BOOST_CHECK_CLOSE( extent.Length(), 0.8, 1e-6 );
    BOOST_CHECK_CLOSE( extent.Center(), 0.825, 1e-6 );
}


BOOST_AUTO_TEST_CASE( LooserProcessTolerancesMakeABiggerLand )
{
    const TOLERANCED_VALUE span = TOLERANCED_VALUE::PlusMinus( 6.0, 0.2 );
    const TOLERANCED_VALUE length = TOLERANCED_VALUE::Range( 0.4, 1.27 );
    const TOLERANCED_VALUE width = TOLERANCED_VALUE::Range( 0.31, 0.51 );

    PROCESS_TOLERANCES tight;
    tight.m_fabrication = 0.0;
    tight.m_placement = 0.0;
    PROCESS_TOLERANCES loose;
    loose.m_fabrication = 0.3;
    loose.m_placement = 0.2;

    const LAND_EXTENT small = CalculateLandExtent( LEAD_STYLE::GULL_WING_LARGE_PITCH, DENSITY_LEVEL::NOMINAL, tight,
                                                   span, length, width );
    const LAND_EXTENT big = CalculateLandExtent( LEAD_STYLE::GULL_WING_LARGE_PITCH, DENSITY_LEVEL::NOMINAL, loose, span,
                                                 length, width );

    BOOST_CHECK_LT( small.Length(), big.Length() );
    BOOST_CHECK_LT( small.m_xMax, big.m_xMax );
}


BOOST_AUTO_TEST_CASE( ChipLandPatternsAreTheLibrarysFromTheResistorAndCapacitorSizes )
{
    struct CASE
    {
        char        m_prefix;
        std::string m_code;
        std::string m_fixture;
    };

    const std::vector<CASE> cases = { { 'R', "0201", "R_0201_0603Metric" }, { 'R', "0402", "R_0402_1005Metric" },
                                      { 'R', "0603", "R_0603_1608Metric" }, { 'R', "0805", "R_0805_2012Metric" },
                                      { 'R', "1206", "R_1206_3216Metric" }, { 'R', "1210", "R_1210_3225Metric" },
                                      { 'R', "1812", "R_1812_4532Metric" }, { 'R', "2010", "R_2010_5025Metric" },
                                      { 'R', "2512", "R_2512_6332Metric" }, { 'C', "0402", "C_0402_1005Metric" },
                                      { 'C', "0603", "C_0603_1608Metric" }, { 'C', "0805", "C_0805_2012Metric" },
                                      { 'C', "1206", "C_1206_3216Metric" }, { 'C', "1210", "C_1210_3225Metric" },
                                      { 'C', "1812", "C_1812_4532Metric" } };

    for( const CASE& c : cases )
    {
        BOOST_TEST_CONTEXT( c.m_fixture )
        {
            std::unique_ptr<FOOTPRINT> library = loadFixture( c.m_fixture );
            BOOST_REQUIRE( library );

            const LAND_PATTERN         pattern = GenerateChipLandPattern( chipSpec( c.m_prefix, c.m_code ), {} );
            std::unique_ptr<FOOTPRINT> made = makeFootprint( pattern );

            BOOST_CHECK_EQUAL( pattern.m_name, c.m_fixture );

            const PAD_DIFFERENCE difference = comparePads( *library, *made );

            BOOST_CHECK_EQUAL( difference.m_compared, 2 );
            BOOST_CHECK_EQUAL( difference.m_missing, 0 );
            BOOST_CHECK_SMALL( difference.m_position, PAD_TOLERANCE );
            BOOST_CHECK_SMALL( difference.m_size, PAD_TOLERANCE );
            g_worstPadDifference = std::max( { g_worstPadDifference, difference.m_position, difference.m_size } );

            // The courtyard is the same rectangle
            const BOX2I libraryCourtyard = courtyardOf( *library );
            const BOX2I madeCourtyard = courtyardOf( *made );

            BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetWidth() - madeCourtyard.GetWidth() ) ),
                               PAD_TOLERANCE );
            BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetHeight() - madeCourtyard.GetHeight() ) ),
                               PAD_TOLERANCE );
        }
    }
}


BOOST_AUTO_TEST_CASE( ASoic8IsTheLibrarysSoic8 )
{
    std::unique_ptr<FOOTPRINT> library = loadFixture( "SOIC-8_3.9x4.9mm_P1.27mm" );
    BOOST_REQUIRE( library );

    const LAND_PATTERN         pattern = GenerateLeadedLandPattern( soic8(), {} );
    std::unique_ptr<FOOTPRINT> made = makeFootprint( pattern );

    BOOST_CHECK_EQUAL( pattern.m_name, "SOIC-8_3.9x4.9mm_P1.27mm" );

    const PAD_DIFFERENCE difference = comparePads( *library, *made );

    BOOST_CHECK_EQUAL( difference.m_compared, 8 );
    BOOST_CHECK_EQUAL( difference.m_missing, 0 );
    BOOST_CHECK_SMALL( difference.m_position, PAD_TOLERANCE );
    BOOST_CHECK_SMALL( difference.m_size, PAD_TOLERANCE );
    g_worstPadDifference = std::max( { g_worstPadDifference, difference.m_position, difference.m_size } );

    // The worked numbers: Zmax 6.9, Gmin 3.0, so a land 1.95 long centered at 2.475, 0.6 wide
    const LAND_PAD& first = pattern.m_pads.front();

    BOOST_CHECK_CLOSE( first.m_x, -2.475, 1e-6 );
    BOOST_CHECK_CLOSE( first.m_width, 1.95, 1e-6 );
    BOOST_CHECK_CLOSE( first.m_height, 0.6, 1e-6 );

    // Pins go down the left and up the right
    BOOST_CHECK_CLOSE( pattern.m_pads[3].m_y, 1.905, 1e-6 );
    BOOST_CHECK_CLOSE( pattern.m_pads[4].m_x, 2.475, 1e-6 );
    BOOST_CHECK_CLOSE( pattern.m_pads[4].m_y, 1.905, 1e-6 );
}


BOOST_AUTO_TEST_CASE( ALqfp48IsTheLibrarysLqfp48 )
{
    std::unique_ptr<FOOTPRINT> library = loadFixture( "LQFP-48_7x7mm_P0.5mm" );
    BOOST_REQUIRE( library );

    const LAND_PATTERN         pattern = GenerateLeadedLandPattern( lqfp48(), {} );
    std::unique_ptr<FOOTPRINT> made = makeFootprint( pattern );

    BOOST_CHECK_EQUAL( pattern.m_name, "LQFP-48_7x7mm_P0.5mm" );

    const PAD_DIFFERENCE difference = comparePads( *library, *made );

    BOOST_CHECK_EQUAL( difference.m_compared, 48 );
    BOOST_CHECK_EQUAL( difference.m_missing, 0 );
    BOOST_CHECK_SMALL( difference.m_position, PAD_TOLERANCE );
    BOOST_CHECK_SMALL( difference.m_size, PAD_TOLERANCE );
    g_worstPadDifference = std::max( { g_worstPadDifference, difference.m_position, difference.m_size } );

    const BOX2I libraryCourtyard = courtyardOf( *library );
    const BOX2I madeCourtyard = courtyardOf( *made );

    BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetWidth() - madeCourtyard.GetWidth() ) ), PAD_TOLERANCE );
    BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetHeight() - madeCourtyard.GetHeight() ) ), PAD_TOLERANCE );
}


BOOST_AUTO_TEST_CASE( AQfn32IsTheLibrarysQfn32WithItsExposedPadAndItsPaste )
{
    std::unique_ptr<FOOTPRINT> library = loadFixture( "QFN-32-1EP_5x5mm_P0.5mm_EP3.1x3.1mm" );
    BOOST_REQUIRE( library );

    const LAND_PATTERN         pattern = GenerateLeadedLandPattern( qfn32(), {} );
    std::unique_ptr<FOOTPRINT> made = makeFootprint( pattern );

    BOOST_CHECK_EQUAL( pattern.m_name, "QFN-32-1EP_5x5mm_P0.5mm_EP3.1x3.1mm" );

    const PAD_DIFFERENCE difference = comparePads( *library, *made );

    // The 32 pins and the exposed pad, number 33
    BOOST_CHECK_EQUAL( difference.m_compared, 33 );
    BOOST_CHECK_EQUAL( difference.m_missing, 0 );
    BOOST_CHECK_SMALL( difference.m_position, PAD_TOLERANCE );
    BOOST_CHECK_SMALL( difference.m_size, PAD_TOLERANCE );
    g_worstPadDifference = std::max( { g_worstPadDifference, difference.m_position, difference.m_size } );

    // The paste pads, the nine of the library's: same sizes, same places
    auto pasteOf = []( const FOOTPRINT& aFootprint )
    {
        std::vector<std::pair<int, int>> places;

        for( const PAD* pad : aFootprint.Pads() )
        {
            if( pad->GetNumber().IsEmpty() )
                places.push_back( { pad->GetPosition().x, pad->GetPosition().y } );
        }

        std::sort( places.begin(), places.end() );
        return places;
    };

    const auto libraryPaste = pasteOf( *library );
    const auto madePaste = pasteOf( *made );

    BOOST_REQUIRE_EQUAL( libraryPaste.size(), 9u );
    BOOST_REQUIRE_EQUAL( madePaste.size(), 9u );

    for( size_t i = 0; i < 9; ++i )
    {
        BOOST_CHECK_SMALL( mm( std::abs( libraryPaste[i].first - madePaste[i].first ) ), PAD_TOLERANCE );
        BOOST_CHECK_SMALL( mm( std::abs( libraryPaste[i].second - madePaste[i].second ) ), PAD_TOLERANCE );
    }

    const BOX2I libraryCourtyard = courtyardOf( *library );
    const BOX2I madeCourtyard = courtyardOf( *made );

    BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetWidth() - madeCourtyard.GetWidth() ) ), PAD_TOLERANCE );
    BOOST_CHECK_SMALL( mm( std::abs( libraryCourtyard.GetHeight() - madeCourtyard.GetHeight() ) ), PAD_TOLERANCE );
}


BOOST_AUTO_TEST_CASE( TheDensityLevelsMatchTheReferenceModelByHand )
{
    // Worked with the footprint generator's own calculator (ipc_pad_size_calculators.py) for the leaded packages at
    // the least and most levels, the nominal being the library's
    struct EXPECTED
    {
        DENSITY_LEVEL m_density;
        double        m_length;
        double        m_center;
        double        m_width;
    };

    LAND_PATTERN_OPTIONS options;

    for( const EXPECTED& e :
         { EXPECTED{ DENSITY_LEVEL::LEAST, 1.65, 2.425, 0.55 }, EXPECTED{ DENSITY_LEVEL::MOST, 2.25, 2.525, 0.65 } } )
    {
        options.m_density = e.m_density;

        const LAND_PATTERN pattern = GenerateLeadedLandPattern( soic8(), options );

        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_width, e.m_length, 1e-6 );
        BOOST_CHECK_CLOSE( -pattern.m_pads[0].m_x, e.m_center, 1e-6 );
        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_height, e.m_width, 1e-6 );
    }

    for( const EXPECTED& e : { EXPECTED{ DENSITY_LEVEL::LEAST, 1.175, 4.1125, 0.25 },
                               EXPECTED{ DENSITY_LEVEL::MOST, 1.775, 4.2125, 0.35 } } )
    {
        options.m_density = e.m_density;

        const LAND_PATTERN pattern = GenerateLeadedLandPattern( lqfp48(), options );

        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_width, e.m_length, 1e-6 );
        BOOST_CHECK_CLOSE( -pattern.m_pads[0].m_x, e.m_center, 1e-6 );
        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_height, e.m_width, 1e-6 );
    }

    for( const EXPECTED& e : { EXPECTED{ DENSITY_LEVEL::LEAST, 0.775, 2.3875, 0.25 },
                               EXPECTED{ DENSITY_LEVEL::MOST, 0.975, 2.4875, 0.25 } } )
    {
        options.m_density = e.m_density;

        const LAND_PATTERN pattern = GenerateLeadedLandPattern( qfn32(), options );

        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_width, e.m_length, 1e-6 );
        BOOST_CHECK_CLOSE( -pattern.m_pads[0].m_x, e.m_center, 1e-6 );
        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_height, e.m_width, 1e-6 );
    }

    for( const EXPECTED& e : { EXPECTED{ DENSITY_LEVEL::LEAST, 0.925, 1.3625, 1.65 },
                               EXPECTED{ DENSITY_LEVEL::MOST, 1.325, 1.5625, 1.85 } } )
    {
        options.m_density = e.m_density;

        const LAND_PATTERN pattern = GenerateChipLandPattern( chipSpec( 'R', "1206" ), options );

        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_width, e.m_length, 1e-6 );
        BOOST_CHECK_CLOSE( -pattern.m_pads[0].m_x, e.m_center, 1e-6 );
        BOOST_CHECK_CLOSE( pattern.m_pads[0].m_height, e.m_width, 1e-6 );
    }
}


BOOST_AUTO_TEST_CASE( TheCourtyardIsThePadsAndTheBodyPlusTheExcessOnTheGrid )
{
    // A chip: the pads' span and the pad or body height, plus the excess on both sides, on the 0.02 grid
    {
        const LAND_PATTERN pattern = GenerateChipLandPattern( chipSpec( 'R', "0603" ), {} );

        double minX, minY, maxX, maxY;
        LAND_PATTERN::Bounds( pattern.m_courtyard, minX, minY, maxX, maxY );

        BOOST_CHECK_EQUAL( pattern.m_courtyard.size(), 4u );
        BOOST_CHECK_CLOSE( maxX - minX, 2.96, 1e-6 );
        BOOST_CHECK_CLOSE( maxY - minY, 1.46, 1e-6 );
        BOOST_CHECK_CLOSE( minX, -maxX, 1e-9 );
    }

    // A small outline package: a cross of the body and the two rows of pads, twelve corners, on the 0.01 grid
    {
        const LAND_PATTERN pattern = GenerateLeadedLandPattern( soic8(), {} );

        double minX, minY, maxX, maxY;
        LAND_PATTERN::Bounds( pattern.m_courtyard, minX, minY, maxX, maxY );

        BOOST_CHECK_EQUAL( pattern.m_courtyard.size(), 12u );
        BOOST_CHECK_CLOSE( maxX, 3.7, 1e-6 ); // the outer pad edge, 3.45, and 0.25
        BOOST_CHECK_CLOSE( maxY, 2.7, 1e-6 ); // the body, 2.45, and 0.25

        // The notch of the cross is the extent of the pad rows: the lands' outermost pad edge, 1.905 + 0.3, and 0.25
        bool hasNotch = false;

        for( const LAND_LINE& line : pattern.m_courtyard )
            hasNotch = hasNotch || std::abs( std::abs( line.m_start.m_y ) - 2.46 ) < 1e-6;

        BOOST_CHECK( hasNotch );

        for( const LAND_LINE& line : pattern.m_courtyard )
        {
            for( double value : { line.m_start.m_x, line.m_start.m_y, line.m_end.m_x, line.m_end.m_y } )
                BOOST_CHECK_SMALL( std::abs( value * 100.0 - std::round( value * 100.0 ) ), 1e-6 );
        }

        // A closed outline: every corner is the start of one line and the end of another
        for( size_t k = 0; k < pattern.m_courtyard.size(); ++k )
        {
            const LAND_POINT& end = pattern.m_courtyard[k].m_end;
            const LAND_POINT& start = pattern.m_courtyard[( k + 1 ) % pattern.m_courtyard.size()].m_start;

            BOOST_CHECK_SMALL( std::hypot( end.m_x - start.m_x, end.m_y - start.m_y ), 1e-9 );
        }
    }

    // The excess is the density level's, or the user's own
    {
        double widths[3];
        int    n = 0;

        for( DENSITY_LEVEL density : { DENSITY_LEVEL::LEAST, DENSITY_LEVEL::NOMINAL, DENSITY_LEVEL::MOST } )
        {
            LAND_PATTERN_OPTIONS options;
            options.m_density = density;

            double minX, minY, maxX, maxY;
            LAND_PATTERN::Bounds( GenerateLeadedLandPattern( lqfp48(), options ).m_courtyard, minX, minY, maxX, maxY );
            widths[n++] = maxX - minX;
        }

        BOOST_CHECK_LT( widths[0], widths[1] );
        BOOST_CHECK_LT( widths[1], widths[2] );

        LAND_PATTERN_OPTIONS own;
        own.m_overrideCourtyardExcess = true;
        own.m_courtyardExcess = 1.0;

        double minX, minY, maxX, maxY;
        LAND_PATTERN::Bounds( GenerateLeadedLandPattern( lqfp48(), own ).m_courtyard, minX, minY, maxX, maxY );

        // The pads reach to 4.9, and the excess is a millimeter
        BOOST_CHECK_CLOSE( maxX, 4.9 + 1.0, 1e-6 );
    }
}


BOOST_AUTO_TEST_CASE( TheFabricationOutlineIsTheBodyWithABevelAtPinOne )
{
    // A chip: its body, four lines
    {
        const LAND_PATTERN pattern = GenerateChipLandPattern( chipSpec( 'R', "0603" ), {} );

        double minX, minY, maxX, maxY;
        LAND_PATTERN::Bounds( pattern.m_fabrication, minX, minY, maxX, maxY );

        BOOST_CHECK_EQUAL( pattern.m_fabrication.size(), 4u );
        BOOST_CHECK_CLOSE( maxX - minX, 1.6, 1e-6 );
        BOOST_CHECK_CLOSE( maxY - minY, 0.825, 1e-6 );
    }

    // A package: five lines, the corner at the top left cut by a quarter of the body, at most a millimeter
    for( const LEADED_SPEC& spec : { soic8(), lqfp48(), qfn32() } )
    {
        const LAND_PATTERN pattern = GenerateLeadedLandPattern( spec, {} );

        double minX, minY, maxX, maxY;
        LAND_PATTERN::Bounds( pattern.m_fabrication, minX, minY, maxX, maxY );

        BOOST_CHECK_EQUAL( pattern.m_fabrication.size(), 5u );
        BOOST_CHECK_CLOSE( maxX - minX, spec.m_bodyX.m_nominal, 1e-6 );
        BOOST_CHECK_CLOSE( maxY - minY, spec.m_bodyY.m_nominal, 1e-6 );

        const double bevel = std::min( 1.0, 0.25 * std::min( spec.m_bodyX.m_nominal, spec.m_bodyY.m_nominal ) );

        BOOST_CHECK_CLOSE( pattern.m_fabrication[0].m_start.m_x, minX + bevel, 1e-6 );
        BOOST_CHECK_CLOSE( pattern.m_fabrication[4].m_start.m_y, minY + bevel, 1e-6 );
    }
}


BOOST_AUTO_TEST_CASE( TheSilkscreenKeepsItsDistanceFromEveryPad )
{
    // The silkscreen's line is 0.12 wide: its edge is 0.2 mm from a pad (0.1 mm on a chip), so its center is 0.06
    // further. No silkscreen is drawn on a pad, and every piece that is drawn is long enough to see.
    struct CASE
    {
        LAND_PATTERN m_pattern;
        double       m_clearance;
    };

    std::vector<CASE> cases;

    for( DENSITY_LEVEL density : { DENSITY_LEVEL::LEAST, DENSITY_LEVEL::NOMINAL, DENSITY_LEVEL::MOST } )
    {
        LAND_PATTERN_OPTIONS options;
        options.m_density = density;

        cases.push_back( { GenerateChipLandPattern( chipSpec( 'R', "0603" ), options ), 0.1 } );
        cases.push_back( { GenerateChipLandPattern( chipSpec( 'R', "1206" ), options ), 0.1 } );
        cases.push_back( { GenerateLeadedLandPattern( soic8(), options ), 0.2 } );
        cases.push_back( { GenerateLeadedLandPattern( lqfp48(), options ), 0.2 } );
        cases.push_back( { GenerateLeadedLandPattern( qfn32(), options ), 0.2 } );
    }

    for( const CASE& c : cases )
    {
        BOOST_TEST_CONTEXT( c.m_pattern.m_name )
        {
            BOOST_CHECK( !c.m_pattern.m_silkscreen.empty() );

            for( const LAND_LINE& line : c.m_pattern.m_silkscreen )
            {
                BOOST_CHECK_GE( std::hypot( line.m_end.m_x - line.m_start.m_x, line.m_end.m_y - line.m_start.m_y ),
                                0.2 - 1e-9 );

                for( const LAND_PAD& pad : signalPads( c.m_pattern ) )
                    BOOST_CHECK_GE( distanceToPad( line, pad ), c.m_clearance + 0.06 - 1e-9 );
            }

            // The pin 1 dot clears the pads too
            for( const LAND_DOT& dot : c.m_pattern.m_silkscreenDots )
            {
                LAND_LINE point = { dot.m_center, dot.m_center };

                for( const LAND_PAD& pad : signalPads( c.m_pattern ) )
                    BOOST_CHECK_GE( distanceToPad( point, pad ), dot.m_radius + c.m_clearance + 0.06 - 1e-9 );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( TheSilkscreenOfAChipRunsBetweenItsPads )
{
    const LAND_PATTERN pattern = GenerateChipLandPattern( chipSpec( 'R', "0603" ), {} );

    // Above and below the body, 0.11 outside it, between the pads
    BOOST_REQUIRE_EQUAL( pattern.m_silkscreen.size(), 2u );

    for( const LAND_LINE& line : pattern.m_silkscreen )
    {
        BOOST_CHECK_CLOSE( std::abs( line.m_start.m_y ), 0.825 / 2.0 + 0.11, 1e-6 );
        BOOST_CHECK_CLOSE( line.m_start.m_y, line.m_end.m_y, 1e-9 );
        BOOST_CHECK_LT( std::abs( line.m_start.m_x ), 0.425 );
    }
}


BOOST_AUTO_TEST_CASE( TheFootprintHasPadsOnTheRightLayersAndTheOutlinesOnTheirs )
{
    const LAND_PATTERN         pattern = GenerateLeadedLandPattern( qfn32(), {} );
    std::unique_ptr<FOOTPRINT> footprint = makeFootprint( pattern );

    int signal = 0;
    int exposed = 0;
    int paste = 0;

    for( const PAD* pad : footprint->Pads() )
    {
        BOOST_CHECK( pad->GetAttribute() == PAD_ATTRIB::SMD );

        if( pad->GetNumber() == wxS( "33" ) )
        {
            ++exposed;
            BOOST_CHECK( pad->IsOnLayer( F_Cu ) && pad->IsOnLayer( F_Mask ) && !pad->IsOnLayer( F_Paste ) );
            BOOST_CHECK( pad->GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::RECTANGLE );
        }
        else if( pad->GetNumber().IsEmpty() )
        {
            ++paste;
            BOOST_CHECK( pad->IsOnLayer( F_Paste ) && !pad->IsOnLayer( F_Cu ) && !pad->IsOnLayer( F_Mask ) );
        }
        else
        {
            ++signal;
            BOOST_CHECK( pad->IsOnLayer( F_Cu ) && pad->IsOnLayer( F_Mask ) && pad->IsOnLayer( F_Paste ) );
            BOOST_CHECK( pad->GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::ROUNDRECT );
            BOOST_CHECK_CLOSE( pad->GetRoundRectRadiusRatio( PADSTACK::ALL_LAYERS ), 0.25, 1e-6 );
        }
    }

    BOOST_CHECK_EQUAL( signal, 32 );
    BOOST_CHECK_EQUAL( exposed, 1 );
    BOOST_CHECK_EQUAL( paste, 9 );

    std::map<PCB_LAYER_ID, int> segments;
    int                         circles = 0;

    for( const BOARD_ITEM* item : footprint->GraphicalItems() )
    {
        if( const PCB_SHAPE* shape = dynamic_cast<const PCB_SHAPE*>( item ) )
        {
            if( shape->GetShape() == SHAPE_T::CIRCLE )
                ++circles;
            else
                ++segments[shape->GetLayer()];
        }
    }

    BOOST_CHECK_EQUAL( segments[F_CrtYd], static_cast<int>( pattern.m_courtyard.size() ) );
    BOOST_CHECK_EQUAL( segments[F_SilkS], static_cast<int>( pattern.m_silkscreen.size() ) );
    BOOST_CHECK_EQUAL( segments[F_Fab], static_cast<int>( pattern.m_fabrication.size() ) );
    BOOST_CHECK_EQUAL( circles, 1 );

    BOOST_CHECK( footprint->GetAttributes() & FP_SMD );
    BOOST_CHECK( !footprint->GetLibDescription().IsEmpty() );
}


BOOST_AUTO_TEST_CASE( AnExposedPadForcesTheHeelBackFromItsClearance )
{
    // A 5 mm QFN has a heel gap of 4.0 mm; an exposed pad of 3.9 mm, with 0.2 mm of clearance each side, needs 4.3
    LEADED_SPEC spec = qfn32();

    spec.m_exposedPadX = spec.m_exposedPadY = 3.9;

    const LAND_PATTERN pattern = GenerateLeadedLandPattern( spec, {} );

    // The land runs from Gmin = 4.3 out to Zmax = 5.75: shorter by 0.15
    BOOST_CHECK_CLOSE( pattern.m_pads[0].m_width, ( 5.75 - 4.3 ) / 2.0, 1e-6 );

    // And the land keeps 0.2 mm from the pad
    const LAND_PAD* exposed = nullptr;

    for( const LAND_PAD& pad : pattern.m_pads )
    {
        if( pad.m_kind == LAND_PAD::KIND::EXPOSED )
            exposed = &pad;
    }

    BOOST_REQUIRE( exposed );
    BOOST_CHECK_GE( ( -pattern.m_pads[0].m_x - pattern.m_pads[0].m_width / 2.0 ) - exposed->m_width / 2.0, 0.2 - 1e-9 );
}


BOOST_AUTO_TEST_CASE( TheModelRefusesDimensionsThatCannotBeBuilt )
{
    for( PACKAGE_FAMILY family :
         { PACKAGE_FAMILY::CHIP, PACKAGE_FAMILY::SOIC, PACKAGE_FAMILY::QFN, PACKAGE_FAMILY::QFP } )
        BOOST_CHECK( IPC_WIZARD_MODEL::ForFamily( family ).Validate().empty() );

    IPC_WIZARD_MODEL chip = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::CHIP );
    chip.m_chip.m_bodyLength = TOLERANCED_VALUE{ 1.7, 1.6, 1.5 };
    BOOST_CHECK_EQUAL( chip.Validate().size(), 1u );

    chip = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::CHIP );
    chip.m_chip.m_terminalLength = TOLERANCED_VALUE::Range( 0.5, 0.9 );
    BOOST_CHECK_EQUAL( chip.Validate().size(), 1u ); // two terminals longer than the body

    IPC_WIZARD_MODEL soic = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::SOIC );
    soic.m_leaded.m_overallX = TOLERANCED_VALUE::Range( 3.0, 3.2 ); // narrower than the body
    BOOST_CHECK( !soic.Validate().empty() );

    soic = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::SOIC );
    soic.m_leaded.m_pitch = 0.0;
    BOOST_CHECK( !soic.Validate().empty() );

    soic = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::SOIC );
    soic.m_leaded.m_leadLength = TOLERANCED_VALUE::Range( 2.9, 3.2 ); // two leads longer than the span
    BOOST_CHECK( !soic.Validate().empty() );

    // More pins than the body is long
    soic = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::SOIC );
    soic.m_leaded.m_pinsY = 7;
    BOOST_CHECK( !soic.Validate().empty() );

    soic.m_leaded.m_bodyY = TOLERANCED_VALUE::Range( 8.55, 8.75 ); // a 14-pin body
    BOOST_CHECK( soic.Validate().empty() );

    IPC_WIZARD_MODEL qfn = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::QFN );
    qfn.m_leaded.m_pinsY = 0;
    BOOST_CHECK( !qfn.Validate().empty() );

    qfn = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::QFN );
    qfn.m_options.m_process.m_fabrication = -0.1;
    BOOST_CHECK( !qfn.Validate().empty() );
}


BOOST_AUTO_TEST_CASE( TheWizardOffersTheFourFamiliesAndAChosenNameWins )
{
    const std::vector<IPC_WIZARD_FAMILY>& families = IpcWizardFamilies();

    BOOST_REQUIRE_EQUAL( families.size(), 4u );
    BOOST_CHECK( families[0].m_family == PACKAGE_FAMILY::CHIP );
    BOOST_CHECK( families[1].m_family == PACKAGE_FAMILY::SOIC );
    BOOST_CHECK( families[2].m_family == PACKAGE_FAMILY::QFN );
    BOOST_CHECK( families[3].m_family == PACKAGE_FAMILY::QFP );

    for( const IPC_WIZARD_FAMILY& family : families )
    {
        BOOST_CHECK( !family.m_name.empty() );
        BOOST_CHECK( !family.m_description.empty() );
        BOOST_CHECK( !family.m_packages.empty() );
    }

    IPC_WIZARD_MODEL model = IPC_WIZARD_MODEL::ForFamily( PACKAGE_FAMILY::QFP );

    BOOST_CHECK_EQUAL( model.Build().m_name, "LQFP-48_7x7mm_P0.5mm" );

    model.m_nameOverride = "My_QFP";
    BOOST_CHECK_EQUAL( model.Build().m_name, "My_QFP" );

    // A density other than nominal is in the name, so it does not replace the nominal footprint
    model.m_nameOverride.clear();
    model.m_options.m_density = DENSITY_LEVEL::MOST;
    BOOST_CHECK_EQUAL( model.Build().m_name, "LQFP-48_7x7mm_P0.5mm_Most" );
}


BOOST_AUTO_TEST_CASE( TheWorstPadDifferenceAgainstTheLibraryIsReported )
{
    // Runs after the comparisons above in this suite: say what the largest difference was
    BOOST_TEST_MESSAGE( "worst pad difference against the library: " << g_worstPadDifference << " mm" );
    BOOST_CHECK_SMALL( g_worstPadDifference, PAD_TOLERANCE );
}


BOOST_AUTO_TEST_SUITE_END()

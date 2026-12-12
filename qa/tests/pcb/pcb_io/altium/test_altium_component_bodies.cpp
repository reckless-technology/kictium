/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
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

/**
 * @file test_altium_component_bodies.cpp
 * Reading Altium's component bodies: the extruded body's outline, heights, side and color, and every body of a
 * component, from the public boards in qa/data (#206).
 */

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/altium/altium_parser_pcb.h>
#include <pcb/pcb_io/altium/altium_pcb_compound_file.h>

#include <compoundfilereader.h>

#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>


namespace
{

const int EXTRUDED_MODEL_TYPE = 0;

std::vector<ACOMPONENTBODY6> readBodies( const std::string& aRelativePath )
{
    const wxString path = wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + aRelativePath );
    ALTIUM_PCB_COMPOUND_FILE file( path );

    const CFB::COMPOUND_FILE_ENTRY* entry = file.FindStream( { "ComponentBodies6", "Data" } );
    BOOST_REQUIRE( entry );

    ALTIUM_BINARY_PARSER         reader( file, entry );
    std::vector<ACOMPONENTBODY6> bodies;

    while( reader.GetRemainingBytes() >= 4 )
        bodies.emplace_back( reader );

    BOOST_REQUIRE_EQUAL( reader.GetRemainingBytes(), 0u );
    return bodies;
}


std::map<uint16_t, std::vector<ACOMPONENTBODY6>> extrudedByComponent( const std::vector<ACOMPONENTBODY6>& aBodies )
{
    std::map<uint16_t, std::vector<ACOMPONENTBODY6>> byComponent;

    for( const ACOMPONENTBODY6& body : aBodies )
    {
        if( body.modelType == EXTRUDED_MODEL_TYPE )
            byComponent[body.component].push_back( body );
    }

    return byComponent;
}


/// Heights in the file are mils with four decimals, so a converted height lands within a nanometer or so
bool isNear( long long aValue, long long aExpected, long long aTolerance = 10 )
{
    return std::llabs( aValue - aExpected ) <= aTolerance;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumComponentBodies )


BOOST_AUTO_TEST_CASE( EveryHiFiveBodyIsAnExtrudedRectangleOfItsOwnComponent )
{
    std::vector<ACOMPONENTBODY6>                           bodies = readBodies( "HiFive/HiFive1.B01.PcbDoc" );
    const std::map<uint16_t, std::vector<ACOMPONENTBODY6>> byComponent = extrudedByComponent( bodies );

    BOOST_CHECK_EQUAL( bodies.size(), 112u );
    BOOST_CHECK_EQUAL( byComponent.size(), 112u );

    for( const ACOMPONENTBODY6& body : bodies )
    {
        BOOST_CHECK_EQUAL( body.modelType, EXTRUDED_MODEL_TYPE );
        BOOST_CHECK_EQUAL( body.outline.size(), 4u );
        BOOST_CHECK( body.layer == ALTIUM_LAYER::MECHANICAL_1 );
        BOOST_CHECK_EQUAL( body.body_projection, 0 );
        BOOST_CHECK_EQUAL( body.standoff_height, 0 );
        BOOST_CHECK_GT( body.overall_height, 0 );
    }

    for( const auto& [component, componentBodies] : byComponent )
        BOOST_CHECK_EQUAL( componentBodies.size(), 1u );
}


BOOST_AUTO_TEST_CASE( AHiFiveBodyKeepsItsHeightColorAndOutline )
{
    std::vector<ACOMPONENTBODY6> bodies = readBodies( "HiFive/HiFive1.B01.PcbDoc" );
    BOOST_REQUIRE( !bodies.empty() );

    // The first record: 43.3071 mil (1.1 mm) tall, Altium's default gray, a rectangle given in 0.0001 mil units
    const ACOMPONENTBODY6& body = bodies.front();

    BOOST_CHECK_EQUAL( body.component, 111 );
    BOOST_CHECK( isNear( body.overall_height, 1100000 ) );
    BOOST_CHECK_EQUAL( body.body_color_3d, 0x808080 );
    BOOST_CHECK_CLOSE( body.body_opacity_3d, 1.0, 1e-9 );
    BOOST_CHECK( !body.is_shape_based );

    BOOST_REQUIRE_EQUAL( body.outline.size(), 4u );

    // 24742936 units of 2.54 nm, rounded to 10 nm as every Altium coordinate is, with the y axis pointing up
    BOOST_CHECK( isNear( body.outline[0].position.x, 62847060, 0 ) );
    BOOST_CHECK( isNear( body.outline[0].position.y, -47471960, 0 ) );
    BOOST_CHECK( isNear( body.outline[2].position.x, 59947060, 0 ) );
    BOOST_CHECK( isNear( body.outline[2].position.y, -42761060, 0 ) );
}


BOOST_AUTO_TEST_CASE( FastinoKeepsBothBodiesOfItsTwoBodyComponents )
{
    std::vector<ACOMPONENTBODY6> bodies = readBodies( "issue24456/Fastino_Ground_Isolator.PcbDoc" );
    const std::map<uint16_t, std::vector<ACOMPONENTBODY6>> byComponent = extrudedByComponent( bodies );

    // 194 bodies in all: 73 extruded, the rest STEP models and other primitives
    BOOST_CHECK_EQUAL( bodies.size(), 194u );
    BOOST_CHECK_EQUAL( byComponent.size(), 40u );

    size_t extrudedCount = 0;
    size_t twoBodyComponents = 0;

    for( const auto& [component, componentBodies] : byComponent )
    {
        extrudedCount += componentBodies.size();

        if( componentBodies.size() == 2 )
            twoBodyComponents++;
    }

    BOOST_CHECK_EQUAL( extrudedCount, 73u );
    BOOST_CHECK_EQUAL( twoBodyComponents, 33u );

    // Every record carries an outline, a STEP body's being its footprint on the board
    for( const ACOMPONENTBODY6& body : bodies )
        BOOST_CHECK_GE( body.outline.size(), 3u );
}


BOOST_AUTO_TEST_CASE( AFastinoTwoBodyComponentStacksOneBodyOnTheOther )
{
    std::vector<ACOMPONENTBODY6> bodies = readBodies( "issue24456/Fastino_Ground_Isolator.PcbDoc" );
    const std::map<uint16_t, std::vector<ACOMPONENTBODY6>> byComponent = extrudedByComponent( bodies );

    auto found = byComponent.find( 16 );
    BOOST_REQUIRE( found != byComponent.end() );
    BOOST_REQUIRE_EQUAL( found->second.size(), 2u );

    const ACOMPONENTBODY6& top = found->second[0];
    const ACOMPONENTBODY6& base = found->second[1];

    // The base rises from the board to 17.7165 mil (0.45 mm); a thin cap sits on it from there to 17.7559 mil
    BOOST_CHECK_EQUAL( base.standoff_height, 0 );
    BOOST_CHECK( isNear( base.overall_height, 450000 ) );
    BOOST_CHECK( isNear( top.standoff_height, 450000 ) );
    BOOST_CHECK( isNear( top.overall_height, 451000 ) );

    // Both on the bottom side, each with its own outline and color
    BOOST_CHECK_EQUAL( base.body_projection, 1 );
    BOOST_CHECK_EQUAL( top.body_projection, 1 );
    BOOST_CHECK( base.layer == static_cast<ALTIUM_LAYER>( static_cast<int>( ALTIUM_LAYER::V7_MECHANICAL_BASE ) + 23 ) );
    BOOST_CHECK_EQUAL( top.body_color_3d, 13421772 );
    BOOST_CHECK_EQUAL( base.body_color_3d, 0 );
    BOOST_CHECK_EQUAL( top.outline.size(), 4u );
    BOOST_CHECK_EQUAL( base.outline.size(), 4u );
    BOOST_CHECK( top.outline[0].position != base.outline[0].position );
}


BOOST_AUTO_TEST_CASE( AFastinoBodyKeepsItsPolygonOutline )
{
    std::vector<ACOMPONENTBODY6> bodies = readBodies( "issue24456/Fastino_Ground_Isolator.PcbDoc" );
    size_t                       largest = 0;

    for( const ACOMPONENTBODY6& body : bodies )
    {
        if( body.modelType == EXTRUDED_MODEL_TYPE )
            largest = std::max( largest, body.outline.size() );
    }

    BOOST_CHECK_EQUAL( largest, 45u );
}


BOOST_AUTO_TEST_CASE( ABodyWithoutAnOutlineStillReads )
{
    // A linked STEP body whose record ends at its properties
    std::vector<ACOMPONENTBODY6> bodies = readBodies( "linked_3d_model/linked_3d_model.PcbDoc" );

    BOOST_REQUIRE_EQUAL( bodies.size(), 1u );
    BOOST_CHECK( bodies.front().outline.empty() );
    BOOST_CHECK( bodies.front().modelName == wxT( "linked_body.step" ) );
}


BOOST_AUTO_TEST_SUITE_END()

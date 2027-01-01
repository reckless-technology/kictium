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
 * component, from the public boards in qa/data, and importing each as a 3D body of its footprint (#206).
 */

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/altium/altium_parser_pcb.h>
#include <pcb/pcb_io/altium/altium_pcb_compound_file.h>
#include <pcb/pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb/pcb_io/altium/altium_pcblib_writer.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include <board.h>
#include <embedded_files.h>
#include <footprint.h>
#include <pcb_3d_body.h>

#include <compoundfilereader.h>

#include <wx/ffile.h>
#include <wx/filename.h>

#include <algorithm>
#include <cmath>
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

/// A footprint turned by \a aDegrees with an embedded STEP model
std::unique_ptr<FOOTPRINT> turnedModelFootprint( BOARD* aBoard, double aDegrees, bool aBottom )
{
    std::unique_ptr<FOOTPRINT> footprint = std::make_unique<FOOTPRINT>( aBoard );
    footprint->SetFPID( LIB_ID( wxS( "Library" ), wxS( "PART" ) ) );
    footprint->SetReference( wxS( "U1" ) );
    footprint->SetPosition( VECTOR2I( 20000000, 20000000 ) );

    const std::string content = "ISO-10303-21;\nHEADER;\nENDSEC;\nEND-ISO-10303-21;\n";

    auto embedded = std::make_shared<EMBEDDED_FILES::EMBEDDED_FILE>();
    embedded->name = wxS( "body.step" );
    embedded->type = EMBEDDED_FILES::EMBEDDED_FILE::FILE_TYPE::MODEL;
    embedded->decompressedData.assign( content.begin(), content.end() );
    embedded->is_valid = true;
    EMBEDDED_FILES::CompressAndEncode( *embedded );
    footprint->GetEmbeddedFiles()->AddFile( embedded );

    FP_3DMODEL model;
    model.m_Filename = wxS( "kicad-embed://body.step" );
    footprint->Add3DModel( &model );

    if( aBottom )
        footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::LEFT_RIGHT );

    footprint->SetOrientationDegrees( aDegrees );
    return footprint;
}


/// A copy of \a aBytes whose one body lies at \a aDegrees in the board's plane (MODEL.2D.ROTATION, five characters)
std::vector<uint8_t> turnedInThePlane( std::vector<uint8_t> aBytes, const std::string& aDegrees )
{
    const std::string from = "|MODEL.2D.ROTATION=0.000";
    const std::string to = "|MODEL.2D.ROTATION=" + aDegrees;
    BOOST_REQUIRE_EQUAL( from.size(), to.size() );

    auto at = std::search( aBytes.begin(), aBytes.end(), from.begin(), from.end() );
    BOOST_REQUIRE( at != aBytes.end() );
    std::copy( to.begin(), to.end(), at );
    return aBytes;
}


wxString fileOf( const std::vector<uint8_t>& aBytes, const wxString& aName )
{
    const wxString path = wxFileName( wxFileName::GetTempDir(), aName ).GetFullPath();
    wxFFile        file( path, wxS( "wb" ) );

    BOOST_REQUIRE( file.IsOpened() );
    BOOST_REQUIRE_EQUAL( file.Write( aBytes.data(), aBytes.size() ), aBytes.size() );
    return path;
}


/// The turn about Z of the one model of the footprint read from \a aBytes, -180 to 180
double modelTurn( const std::vector<uint8_t>& aBytes, bool aIsLibrary )
{
    PCB_IO_ALTIUM_DESIGNER     plugin;
    std::unique_ptr<BOARD>     board;
    std::unique_ptr<FOOTPRINT> loaded;
    const FOOTPRINT*           footprint = nullptr;

    if( aIsLibrary )
    {
        loaded = plugin.FootprintLoad( fileOf( aBytes, wxS( "kictium_turn.PcbLib" ) ), wxS( "PART" ) );
        footprint = loaded.get();
    }
    else
    {
        board = plugin.LoadBoard( fileOf( aBytes, wxS( "kictium_turn.PcbDoc" ) ), nullptr );
        BOOST_REQUIRE_EQUAL( board->Footprints().size(), 1u );
        footprint = board->Footprints().front();
    }

    BOOST_REQUIRE( footprint );
    BOOST_REQUIRE_EQUAL( footprint->Models().size(), 1u );
    return std::remainder( footprint->Models().front().m_Rotation.z, 360.0 );
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumComponentBodies )


// Altium turns a body's model in the board's plane by MODEL.2D.ROTATION, anticlockwise seen from the top, after the
// model's own turns. The outlines Altium stores with its bodies show it. A model's Z turn in KiCad's terms goes the
// other way, so the plane's turn is taken from it on the top side; on the bottom side the flip mirrors it back
BOOST_AUTO_TEST_CASE( AModelTurnedInThePlaneTurnsTheWayItsSideDoes )
{
    for( const bool bottom : { false, true } )
    {
        for( const double orientation : { 0.0, 90.0 } )
        {
            BOOST_TEST_CONTEXT( ( bottom ? "bottom" : "top" ) << ", footprint at " << orientation )
            {
                BOARD board;
                board.Add( turnedModelFootprint( &board, orientation, bottom ).release() );

                const std::vector<uint8_t> bytes = ALTIUM_PCBDOC_WRITER().Serialize( board );
                const double               plain = modelTurn( bytes, false );
                const double               turned = modelTurn( turnedInThePlane( bytes, "90.00" ), false );

                BOOST_CHECK_SMALL( std::remainder( turned - plain - ( bottom ? 90.0 : -90.0 ), 360.0 ), 1e-6 );
            }
        }
    }

    // A library's footprint is on the top side
    std::unique_ptr<FOOTPRINT> footprint = turnedModelFootprint( nullptr, 0.0, false );

    const std::vector<uint8_t> bytes = ALTIUM_PCBLIB_WRITER().Serialize( { footprint.get() } );
    const double               turned = modelTurn( turnedInThePlane( bytes, "90.00" ), true );

    BOOST_CHECK_SMALL( std::remainder( turned - modelTurn( bytes, true ) + 90.0, 360.0 ), 1e-6 );
}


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


namespace
{
std::unique_ptr<BOARD> importBoard( const std::string& aRelativePath )
{
    PCB_IO_ALTIUM_DESIGNER altium;
    return std::unique_ptr<BOARD>(
            altium.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/" + aRelativePath, nullptr ) );
}


std::map<size_t, size_t> footprintsByBodyCount( const BOARD& aBoard )
{
    std::map<size_t, size_t> counts;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( !footprint->Bodies().empty() )
            counts[footprint->Bodies().size()]++;
    }

    return counts;
}
} // namespace


BOOST_AUTO_TEST_CASE( EveryHiFiveBodyImportsWithItsOwnOutline )
{
    std::unique_ptr<BOARD> board = importBoard( "HiFive/HiFive1.B01.PcbDoc" );
    BOOST_REQUIRE( board );

    const std::map<size_t, size_t> counts = footprintsByBodyCount( *board );
    BOOST_CHECK_EQUAL( counts.size(), 1u );
    BOOST_CHECK_EQUAL( counts.count( 1 ) ? counts.at( 1 ) : 0, 112u );

    for( const FOOTPRINT* footprint : board->Footprints() )
    {
        for( const PCB_3D_BODY* body : footprint->Bodies() )
        {
            BOOST_CHECK( body->GetExtruded()->HasOwnOutline() );
            BOOST_CHECK_EQUAL( body->GetBoardOutline().COutline( 0 ).PointCount(), 4 );
            BOOST_CHECK_GT( body->GetExtruded()->m_height, 0 );
            BOOST_CHECK_EQUAL( body->GetExtruded()->m_standoff, 0 );
        }
    }
}


BOOST_AUTO_TEST_CASE( EveryImportedBodyLiesWhereAltiumDrewIt )
{
    // The bodies read straight from the file against those the import made of them. The import moves the whole board
    // by one offset, so every body's box is its record's box moved by the same amount.
    const std::vector<ACOMPONENTBODY6> records = readBodies( "HiFive/HiFive1.B01.PcbDoc" );
    std::unique_ptr<BOARD>             board = importBoard( "HiFive/HiFive1.B01.PcbDoc" );
    BOOST_REQUIRE( board );

    std::vector<BOX2I> expected;
    BOX2I              expectedAll;

    for( const ACOMPONENTBODY6& record : records )
    {
        BOX2I box( record.outline[0].position, VECTOR2I( 0, 0 ) );

        for( const ALTIUM_VERTICE& vertex : record.outline )
            box.Merge( vertex.position );

        expected.push_back( box );
        expectedAll = expectedAll.GetWidth() == 0 ? box : expectedAll.Merge( box );
    }

    std::vector<BOX2I> imported;
    BOX2I              importedAll;

    for( const FOOTPRINT* footprint : board->Footprints() )
    {
        for( const PCB_3D_BODY* body : footprint->Bodies() )
        {
            const BOX2I box = body->GetBoardOutline().BBox();
            imported.push_back( box );
            importedAll = importedAll.GetWidth() == 0 ? box : importedAll.Merge( box );
        }
    }

    BOOST_REQUIRE_EQUAL( imported.size(), expected.size() );

    const VECTOR2I shift = importedAll.GetOrigin() - expectedAll.GetOrigin();
    size_t         placed = 0;

    for( const BOX2I& box : expected )
    {
        for( const BOX2I& candidate : imported )
        {
            if( std::llabs( candidate.GetLeft() - box.GetLeft() - shift.x ) <= 1
                && std::llabs( candidate.GetTop() - box.GetTop() - shift.y ) <= 1
                && std::llabs( candidate.GetWidth() - box.GetWidth() ) <= 1
                && std::llabs( candidate.GetHeight() - box.GetHeight() ) <= 1 )
            {
                placed++;
                break;
            }
        }
    }

    BOOST_CHECK_EQUAL( placed, expected.size() );
}


BOOST_AUTO_TEST_CASE( AnImportedBodyKeepsItsHeightAndColor )
{
    std::unique_ptr<BOARD> board = importBoard( "HiFive/HiFive1.B01.PcbDoc" );
    BOOST_REQUIRE( board );

    // 1.1 mm tall in Altium's default gray, 0x808080, fully opaque
    size_t tallGray = 0;

    for( const FOOTPRINT* footprint : board->Footprints() )
    {
        for( const PCB_3D_BODY* body : footprint->Bodies() )
        {
            const EXTRUDED_3D_BODY* extruded = body->GetExtruded();

            if( isNear( extruded->m_height, 1100000 ) && std::abs( extruded->m_color.r - 128 / 255.0 ) < 1e-6
                && std::abs( extruded->m_color.b - 128 / 255.0 ) < 1e-6 && extruded->m_color.a == 1.0 )
            {
                tallGray++;
            }
        }
    }

    // The HiFive's five 43.3071 mil bodies
    BOOST_CHECK_EQUAL( tallGray, 5u );
}


BOOST_AUTO_TEST_CASE( FastinosTwoBodyPartsImportBothBodies )
{
    std::unique_ptr<BOARD> board = importBoard( "issue24456/Fastino_Ground_Isolator.PcbDoc" );
    BOOST_REQUIRE( board );

    // 73 extruded bodies on 40 footprints: 33 with two, 7 with one. One footprint has a 10 um body on each side of
    // the board; the body on the far side cannot be extruded from the footprint's side, so it is left out with a
    // warning, and that footprint keeps one.
    const std::map<size_t, size_t> counts = footprintsByBodyCount( *board );
    BOOST_CHECK_EQUAL( counts.count( 2 ) ? counts.at( 2 ) : 0, 32u );
    BOOST_CHECK_EQUAL( counts.count( 1 ) ? counts.at( 1 ) : 0, 8u );

    // A stacked pair: a base from the board to 0.45 mm and a thin cap on it, each on the footprint's own side
    size_t stacks = 0;

    for( const FOOTPRINT* footprint : board->Footprints() )
    {
        if( footprint->Bodies().size() != 2 )
            continue;

        const EXTRUDED_3D_BODY* first = footprint->Bodies()[0]->GetExtruded();
        const EXTRUDED_3D_BODY* second = footprint->Bodies()[1]->GetExtruded();

        if( first->m_standoff == second->m_height || second->m_standoff == first->m_height )
            stacks++;
    }

    BOOST_CHECK_EQUAL( stacks, 32u );
}


BOOST_AUTO_TEST_SUITE_END()

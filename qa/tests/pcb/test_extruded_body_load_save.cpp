#include <qa_utils/file_utils.h>
#include <boost/test/unit_test.hpp>
#include <footprint.h>
#include <pcb_3d_body.h>
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>
#include <settings/settings_manager.h>
#include <board.h>
#include <filesystem>
#include <fstream>
#include <sstream>

BOOST_AUTO_TEST_SUITE( ExtrudedBodyLoadSave )

BOOST_AUTO_TEST_CASE( FullRoundTrip )
{
    SETTINGS_MANAGER settingsManager;

    FOOTPRINT         footprint( nullptr );
    EXTRUDED_3D_BODY& body = *footprint.EnsureBody().MutableExtruded();
    body.m_height = pcbIUScale.mmToIU( 2.5 );
    body.m_standoff = pcbIUScale.mmToIU( 0.1 );
    body.m_layer = F_CrtYd;
    body.m_material = EXTRUSION_MATERIAL::METAL;
    body.m_color = KIGFX::COLOR4D( 0.8, 0.4, 0.0, 0.9 );
    body.m_offset = VECTOR3D( 1.0, -0.5, 0.2 );
    body.m_scale = VECTOR3D( 1.5, 0.8, 2.0 );
    body.m_rotation = VECTOR3D( 10.0, 20.0, 45.0 );
    body.m_show = false;

    KI_TEST::SCOPED_TEMP_DIR tempLib( "kicad_qa_extruded_body_roundtrip" );
    const auto               libPath = tempLib.CreateChildDir( "extruded_body_roundtrip.pretty" );
    const auto               savePath = libPath / "extruded_body_roundtrip.kicad_mod";

    footprint.SetFPID( LIB_ID( "", savePath.stem().string() ) );
    KI_TEST::DumpFootprintToFile( footprint, savePath );

    std::unique_ptr<FOOTPRINT> loaded = KI_TEST::ReadFootprintFromFile( savePath, savePath.stem().string() );
    BOOST_REQUIRE( loaded != nullptr );

    BOOST_REQUIRE( loaded->HasBody() );
    const EXTRUDED_3D_BODY* lb = loaded->GetBody()->GetExtruded();

    BOOST_CHECK_EQUAL( lb->m_height, body.m_height );
    BOOST_CHECK_EQUAL( lb->m_standoff, body.m_standoff );
    BOOST_CHECK_EQUAL( lb->m_layer, body.m_layer );
    BOOST_CHECK_EQUAL( static_cast<int>( lb->m_material ), static_cast<int>( body.m_material ) );
    BOOST_CHECK_CLOSE( lb->m_color.r, body.m_color.r, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_color.g, body.m_color.g, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_color.b, body.m_color.b, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_color.a, body.m_color.a, 0.01 );

    BOOST_CHECK_CLOSE( lb->m_offset.x, body.m_offset.x, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_offset.y, body.m_offset.y, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_offset.z, body.m_offset.z, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.x, body.m_scale.x, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.y, body.m_scale.y, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.z, body.m_scale.z, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.x, body.m_rotation.x, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.y, body.m_rotation.y, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.z, body.m_rotation.z, 0.01 );

    BOOST_CHECK_EQUAL( lb->m_show, body.m_show );
}

BOOST_AUTO_TEST_CASE( DefaultsRoundTrip )
{
    SETTINGS_MANAGER settingsManager;

    FOOTPRINT         footprint( nullptr );
    EXTRUDED_3D_BODY& body = *footprint.EnsureBody().MutableExtruded();
    body.m_height = pcbIUScale.mmToIU( 5.0 );
    // Leave everything else at defaults

    KI_TEST::SCOPED_TEMP_DIR tempLib( "kicad_qa_extruded_body_defaults_roundtrip" );
    const auto               libPath = tempLib.CreateChildDir( "extruded_body_defaults_roundtrip.pretty" );
    const auto               savePath = libPath / "extruded_body_defaults_roundtrip.kicad_mod";
    footprint.SetFPID( LIB_ID( "", savePath.stem().string() ) );

    KI_TEST::DumpFootprintToFile( footprint, savePath );

    std::unique_ptr<FOOTPRINT> loaded = KI_TEST::ReadFootprintFromFile( savePath, savePath.stem().string() );
    BOOST_REQUIRE( loaded != nullptr );
    BOOST_REQUIRE( loaded->HasBody() );

    const EXTRUDED_3D_BODY* lb = loaded->GetBody()->GetExtruded();
    BOOST_CHECK_EQUAL( lb->m_height, body.m_height );
    BOOST_CHECK_EQUAL( lb->m_standoff, 0 );
    BOOST_CHECK_EQUAL( lb->m_layer, UNDEFINED_LAYER );
    BOOST_CHECK_EQUAL( static_cast<int>( lb->m_material ), static_cast<int>( EXTRUSION_MATERIAL::PLASTIC ) );
    BOOST_CHECK( lb->m_color == KIGFX::COLOR4D::UNSPECIFIED );

    BOOST_CHECK_CLOSE( lb->m_offset.x, 0.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_offset.y, 0.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_offset.z, 0.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.x, 1.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.y, 1.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_scale.z, 1.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.x, 0.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.y, 0.0, 0.01 );
    BOOST_CHECK_CLOSE( lb->m_rotation.z, 0.0, 0.01 );

    BOOST_CHECK_EQUAL( lb->m_show, true );
}

BOOST_AUTO_TEST_CASE( NoExtrudedBodyRoundTrip )
{
    SETTINGS_MANAGER settingsManager;

    FOOTPRINT footprint( nullptr );

    KI_TEST::SCOPED_TEMP_DIR tempLib( "kicad_qa_extruded_body_none_roundtrip" );
    const auto               libPath = tempLib.CreateChildDir( "extruded_body_none_roundtrip.pretty" );
    const auto               savePath = libPath / "extruded_body_none_roundtrip.kicad_mod";
    footprint.SetFPID( LIB_ID( "", savePath.stem().string() ) );

    KI_TEST::DumpFootprintToFile( footprint, savePath );

    std::unique_ptr<FOOTPRINT> loaded = KI_TEST::ReadFootprintFromFile( savePath, savePath.stem().string() );
    BOOST_REQUIRE( loaded != nullptr );
    BOOST_CHECK( !loaded->HasBody() );
}

namespace
{
SHAPE_POLY_SET squareOutline( int aLeft, int aTop, int aSide )
{
    SHAPE_LINE_CHAIN chain;
    chain.Append( aLeft, aTop );
    chain.Append( aLeft + aSide, aTop );
    chain.Append( aLeft + aSide, aTop + aSide );
    chain.Append( aLeft, aTop + aSide );
    chain.SetClosed( true );

    SHAPE_POLY_SET outline;
    outline.AddOutline( chain );
    return outline;
}


std::string readText( const std::filesystem::path& aPath )
{
    std::ifstream      in( aPath );
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}


size_t countOf( const std::string& aText, const std::string& aNeedle )
{
    size_t count = 0;

    for( size_t at = aText.find( aNeedle ); at != std::string::npos; at = aText.find( aNeedle, at + 1 ) )
        count++;

    return count;
}
} // namespace


// Two bodies come back as two, the first with its own outline and the second taking the Fab layer's (#206)
BOOST_AUTO_TEST_CASE( SeveralBodiesRoundTripWithTheirOwnOutlines )
{
    SETTINGS_MANAGER settingsManager;

    FOOTPRINT footprint( nullptr );

    PCB_3D_BODY* outlined = new PCB_3D_BODY( &footprint );
    footprint.Add( outlined, ADD_MODE::APPEND );
    outlined->MutableExtruded()->m_height = pcbIUScale.mmToIU( 1.2 );
    outlined->MutableExtruded()->m_standoff = pcbIUScale.mmToIU( 0.4 );
    outlined->SetBoardOutline(
            squareOutline( pcbIUScale.mmToIU( -1 ), pcbIUScale.mmToIU( -1 ), pcbIUScale.mmToIU( 2 ) ) );

    PCB_3D_BODY* layered = new PCB_3D_BODY( &footprint );
    footprint.Add( layered, ADD_MODE::APPEND );
    layered->MutableExtruded()->m_height = pcbIUScale.mmToIU( 0.4 );
    layered->MutableExtruded()->m_layer = F_Fab;

    KI_TEST::SCOPED_TEMP_DIR tempLib( "kicad_qa_extruded_body_several" );
    const auto               libPath = tempLib.CreateChildDir( "extruded_body_several.pretty" );
    const auto               savePath = libPath / "extruded_body_several.kicad_mod";

    footprint.SetFPID( LIB_ID( "", savePath.stem().string() ) );
    KI_TEST::DumpFootprintToFile( footprint, savePath );

    // Only the body with an outline of its own writes the token KiCad does not know
    BOOST_CHECK_EQUAL( countOf( readText( savePath ), "(outline" ), 1u );

    std::unique_ptr<FOOTPRINT> loaded = KI_TEST::ReadFootprintFromFile( savePath, savePath.stem().string() );
    BOOST_REQUIRE( loaded != nullptr );
    BOOST_REQUIRE_EQUAL( loaded->Bodies().size(), 2u );

    const EXTRUDED_3D_BODY* first = loaded->Bodies()[0]->GetExtruded();
    const EXTRUDED_3D_BODY* second = loaded->Bodies()[1]->GetExtruded();

    BOOST_CHECK( *first == *outlined->GetExtruded() );
    BOOST_CHECK( first->HasOwnOutline() );
    BOOST_CHECK_EQUAL( first->m_standoff, pcbIUScale.mmToIU( 0.4 ) );

    BOOST_CHECK( !second->HasOwnOutline() );
    BOOST_CHECK_EQUAL( second->m_layer, F_Fab );
    BOOST_CHECK_EQUAL( second->m_height, pcbIUScale.mmToIU( 0.4 ) );
}


// A footprint whose bodies have no outline of their own stays readable by KiCad: no outline token at all
BOOST_AUTO_TEST_CASE( ABodyWithoutItsOwnOutlineWritesNoOutline )
{
    SETTINGS_MANAGER settingsManager;

    FOOTPRINT footprint( nullptr );
    footprint.EnsureBody().MutableExtruded()->m_height = pcbIUScale.mmToIU( 1 );

    KI_TEST::SCOPED_TEMP_DIR tempLib( "kicad_qa_extruded_body_no_outline" );
    const auto               libPath = tempLib.CreateChildDir( "extruded_body_no_outline.pretty" );
    const auto               savePath = libPath / "extruded_body_no_outline.kicad_mod";

    footprint.SetFPID( LIB_ID( "", savePath.stem().string() ) );
    KI_TEST::DumpFootprintToFile( footprint, savePath );

    const std::string text = readText( savePath );
    BOOST_CHECK_EQUAL( countOf( text, "(type extruded)" ), 1u );
    BOOST_CHECK_EQUAL( countOf( text, "(outline" ), 0u );
}


// The outline is kept in the footprint's frame, so it follows the footprint as it moves, turns and flips
BOOST_AUTO_TEST_CASE( AnOwnOutlineFollowsItsFootprint )
{
    BOARD      board;
    FOOTPRINT* footprint = new FOOTPRINT( &board );
    board.Add( footprint );
    footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 20 ) ) );

    PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
    footprint->Add( body, ADD_MODE::APPEND );
    body->MutableExtruded()->m_height = pcbIUScale.mmToIU( 1 );

    // A 2 mm by 1 mm box to the right of the footprint's origin
    SHAPE_LINE_CHAIN chain;
    chain.Append( pcbIUScale.mmToIU( 11 ), pcbIUScale.mmToIU( 20 ) );
    chain.Append( pcbIUScale.mmToIU( 13 ), pcbIUScale.mmToIU( 20 ) );
    chain.Append( pcbIUScale.mmToIU( 13 ), pcbIUScale.mmToIU( 21 ) );
    chain.Append( pcbIUScale.mmToIU( 11 ), pcbIUScale.mmToIU( 21 ) );
    chain.SetClosed( true );

    SHAPE_POLY_SET outline;
    outline.AddOutline( chain );
    body->SetBoardOutline( outline );

    BOOST_CHECK( body->GetBoardOutline().BBox() == outline.BBox() );

    footprint->Move( VECTOR2I( pcbIUScale.mmToIU( 5 ), 0 ) );
    BOX2I moved = body->GetBoardOutline().BBox();
    BOOST_CHECK_EQUAL( moved.GetLeft(), pcbIUScale.mmToIU( 16 ) );
    BOOST_CHECK_EQUAL( moved.GetTop(), pcbIUScale.mmToIU( 20 ) );

    // A quarter turn about the footprint's origin, now at (15, 20): the box hangs above it
    footprint->Rotate( footprint->GetPosition(), ANGLE_90 );
    BOX2I turned = body->GetBoardOutline().BBox();
    BOOST_CHECK_EQUAL( turned.GetWidth(), pcbIUScale.mmToIU( 1 ) );
    BOOST_CHECK_EQUAL( turned.GetHeight(), pcbIUScale.mmToIU( 2 ) );
    BOOST_CHECK_EQUAL( turned.GetBottom(), pcbIUScale.mmToIU( 19 ) );

    // To the back, flipped left to right about its origin: the box now hangs below it
    footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );
    BOX2I flipped = body->GetBoardOutline().BBox();
    BOOST_CHECK( footprint->IsFlipped() );
    BOOST_CHECK_EQUAL( flipped.GetHeight(), pcbIUScale.mmToIU( 2 ) );
    BOOST_CHECK_EQUAL( flipped.GetTop(), pcbIUScale.mmToIU( 21 ) );
}

BOOST_AUTO_TEST_SUITE_END()

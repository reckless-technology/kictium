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

/*
 * Verifies that Edge_Cuts graphics living inside a footprint are exported as board cutouts in the
 * IDFv3 .emn output. issue5854.kicad_pcb is a DIP-14 footprint carrying an fp_rect on Edge.Cuts (a
 * rectangular board cavity) inside a rectangular board outline; the exporter must emit the board
 * outline as loop 0 and the footprint cutout as loop 1.
 */

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <qa_utils/file_utils.h>
#include <boost/test/unit_test.hpp>

#include <pcb_utils/board_file_utils.h>
#include <geometry/shape_segment.h>
#include <exporters/export_idf.h>
#include <base_units.h>
#include <board.h>
#include <filename_resolver.h>
#include <io/idf/idf_parser.h>
#include <footprint.h>
#include <pcb_3d_body.h>
#include <3d_rendering/3d_placeholder_utils.h>
#include <geometry/eda_angle.h>
#include <jobs/job_export_pcb_idf.h>
#include <pcb_shape.h>
#include <reporter.h>

#include <wx/string.h>

// OpenCASCADE defines NONLS, which hides functions of windows.h that board.h needs: keep it last.
#include <exporters/step/step_pcb_model.h>
#include <TopLoc_Location.hxx>
#include <gp_Pnt.hxx>


namespace
{

/// Return the BOARD_OUTLINE loops found in an IDFv3 .emn file, keyed by loop index with their
/// point coordinates in IDF units (mm). Loop 0 is the board perimeter; any index greater than 0
/// is a cutout.
std::map<int, std::vector<VECTOR2D>> ReadBoardOutlineLoops( const std::filesystem::path& aEmnPath )
{
    std::ifstream in( aEmnPath );
    BOOST_REQUIRE_MESSAGE( in, "Cannot open exported .emn: " << aEmnPath.string() );

    std::map<int, std::vector<VECTOR2D>> loops;
    std::string                          line;
    bool                                 inSection = false;

    while( std::getline( in, line ) )
    {
        if( line.find( ".BOARD_OUTLINE" ) != std::string::npos )
        {
            inSection = true;
            continue;
        }

        if( line.find( ".END_BOARD_OUTLINE" ) != std::string::npos )
            break;

        if( !inSection )
            continue;

        std::istringstream       ss( line );
        std::vector<std::string> tokens;

        for( std::string tok; ss >> tok; )
            tokens.push_back( tok );

        // A point record is "<loopIndex> <x> <y> <angle>"; skip the owner line and the single-value
        // thickness header, which would otherwise be miscounted as a loop index.
        if( tokens.size() < 4 )
            continue;

        const std::string& first = tokens.front();
        const bool         isLoopIndex = std::all_of( first.begin(), first.end(),
                                                      []( unsigned char c )
                                                      {
                                                  return std::isdigit( c );
                                                      } );

        if( isLoopIndex )
        {
            loops[std::stoi( first )].emplace_back( std::stod( tokens[1] ), std::stod( tokens[2] ) );
        }
    }

    return loops;
}


/// Check that each expected point (board internal units) appears in @p aLoopPoints (IDF mm,
/// Y mirrored). Coordinate checks make a mirrored or displaced cutout fail, not just a
/// missing one.
void CheckLoopContainsPoints( const std::vector<VECTOR2D>& aLoopPoints, const std::vector<VECTOR2I>& aExpectedIU )
{
    for( const VECTOR2I& expected : aExpectedIU )
    {
        const double expX = expected.x * pcbIUScale.MM_PER_IU;
        const double expY = -expected.y * pcbIUScale.MM_PER_IU;

        const bool found = std::any_of( aLoopPoints.begin(), aLoopPoints.end(),
                                        [&]( const VECTOR2D& pt )
                                        {
                                            return std::abs( pt.x - expX ) < 1e-3 && std::abs( pt.y - expY ) < 1e-3;
                                        } );

        BOOST_CHECK_MESSAGE( found, "Cutout corner (" << expX << ", " << expY << ") missing from exported loop" );
    }
}


/// Return the footprint's Edge_Cuts cutout shape, requiring exactly one.
PCB_SHAPE* GetCutoutShape( FOOTPRINT* aFootprint )
{
    PCB_SHAPE* cutout = nullptr;

    for( BOARD_ITEM* item : aFootprint->GraphicalItems() )
    {
        if( item->Type() != PCB_SHAPE_T || item->GetLayer() != Edge_Cuts )
            continue;

        BOOST_REQUIRE( !cutout );
        cutout = static_cast<PCB_SHAPE*>( item );
    }

    BOOST_REQUIRE( cutout );
    return cutout;
}


void AddBoardEdge( BOARD& aBoard )
{
    PCB_SHAPE* edge = new PCB_SHAPE( &aBoard, SHAPE_T::RECTANGLE );
    edge->SetLayer( Edge_Cuts );
    edge->SetStart( VECTOR2I( 0, 0 ) );
    edge->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 90 ), pcbIUScale.mmToIU( 60 ) ) );
    aBoard.Add( edge );
}


/// Corners in millimeters about the footprint, with no symmetry
std::vector<VECTOR2I> LopsidedOutline()
{
    std::vector<VECTOR2I> corners;

    for( const VECTOR2I& corner : { VECTOR2I( 1, 1 ), VECTOR2I( 5, 1 ), VECTOR2I( 5, 2 ), VECTOR2I( 2, 4 ) } )
        corners.emplace_back( pcbIUScale.mmToIU( corner.x ), pcbIUScale.mmToIU( corner.y ) );

    return corners;
}


/// A footprint with one body 3 mm high; its outline is its own unless @p aOutline is empty
FOOTPRINT* AddPart( BOARD& aBoard, const wxString& aReference, const wxString& aPart, const VECTOR2I& aPosition,
                    const std::vector<VECTOR2I>& aOutline, bool aIsBottom, double aDegrees )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetReference( aReference );
    footprint->SetValue( aPart );
    footprint->SetFPID( LIB_ID( wxS( "parts" ), aPart ) );
    footprint->SetAttributes( FP_SMD );
    footprint->SetPosition( aPosition );
    aBoard.Add( footprint );

    PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
    body->MutableExtruded()->m_height = pcbIUScale.mmToIU( 3 );

    if( !aOutline.empty() )
    {
        SHAPE_POLY_SET outline;
        outline.NewOutline();

        for( const VECTOR2I& corner : aOutline )
            outline.Append( aPosition + corner );

        body->SetBoardOutline( outline );
    }

    footprint->Add( body, ADD_MODE::APPEND );

    if( aIsBottom )
        footprint->Flip( aPosition, FLIP_DIRECTION::TOP_BOTTOM );

    footprint->SetOrientation( EDA_ANGLE( aDegrees, DEGREES_T ) );
    return footprint;
}


/// What the IDF parser reads back from an export
struct EXPORTED
{
    struct PART
    {
        std::string           geometry;
        std::string           name;
        bool                  isBottom = false;
        std::vector<VECTOR2D> corners; // on the board, millimeters, y upwards
    };

    std::map<std::string, PART> parts;    // by reference
    wxString                    messages; // what the export reported

    /// How many library entries the parts of this name use
    int EntriesOf( const std::string& aName ) const
    {
        std::set<std::string> entries;

        for( const auto& [reference, part] : parts )
        {
            if( part.name == aName )
                entries.insert( part.geometry );
        }

        return static_cast<int>( entries.size() );
    }
};


EXPORTED Export( BOARD& aBoard )
{
    KI_TEST::SCOPED_TEMP_DIR outDir( wxS( "kicad_idf_body_test" ) );

    const std::filesystem::path emnPath = outDir.Path() / "bodies.emn";

    JOB_EXPORT_PCB_IDF job;
    job.m_originMode = IDF_SETTINGS::COORD_ORIGIN::USER;
    FILENAME_RESOLVER  resolver;
    WX_STRING_REPORTER reporter;

    IDF_EXPORTER exporter( &aBoard, &resolver, &job, &reporter );

    BOOST_REQUIRE_MESSAGE( exporter.Export( KI_TEST::ToWxPath( emnPath ) ), reporter.GetMessages() );

    IDF3_BOARD idf( IDF3::CAD_TYPE::CAD_ELEC );
    BOOST_REQUIRE_MESSAGE( idf.ReadFile( KI_TEST::ToWxPath( emnPath ), true ), idf.GetError() );

    EXPORTED exported;
    exported.messages = reporter.GetMessages();

    for( const auto& [reference, component] : *idf.GetComponents() )
    {
        double          x = 0.0, y = 0.0, angle = 0.0;
        IDF3::IDF_LAYER side = IDF3::IDF_LAYER::LYR_INVALID;

        BOOST_REQUIRE( component->GetPosition( x, y, angle, side ) );

        for( IDF3_COMP_OUTLINE_DATA* data : *component->GetOutlinesData() )
        {
            EXPORTED::PART& part = exported.parts[reference];
            part.geometry = data->GetOutline()->GetGeomName();
            part.name = data->GetOutline()->GetPartName();
            part.isBottom = side == IDF3::IDF_LAYER::LYR_BOTTOM;

            for( IDF_OUTLINE* outline : *data->GetOutline()->GetOutlines() )
            {
                for( IDF_SEGMENT* segment : *outline )
                {
                    // Section 3.12: flipped about its own Y axis, then turned counterclockwise as seen from its
                    // own side, then moved to its place
                    VECTOR2D     point( segment->startPoint.x, segment->startPoint.y );
                    const double turn = ( part.isBottom ? -angle : angle ) * M_PI / 180.0;

                    if( part.isBottom )
                        point.x = -point.x;

                    part.corners.emplace_back( x + point.x * cos( turn ) - point.y * sin( turn ),
                                               y + point.x * sin( turn ) + point.y * cos( turn ) );
                }
            }
        }
    }

    return exported;
}


void CheckPlacedAsStep( const EXPORTED& aExported, const FOOTPRINT* aFootprint )
{
    const std::string reference = aFootprint->GetReference().ToStdString();

    BOOST_TEST_CONTEXT( reference )
    {
        BOOST_REQUIRE( aExported.parts.contains( reference ) );

        const EXPORTED::PART& part = aExported.parts.at( reference );
        const PCB_3D_BODY&    body = *aFootprint->GetBody();
        SHAPE_POLY_SET        placed;

        BOOST_REQUIRE( GetBodyOutline( aFootprint, &body, placed ) );
        ApplyExtrusionTransform( placed, body.GetExtruded(), aFootprint->GetPosition() );

        BOOST_CHECK_EQUAL( part.isBottom, aFootprint->IsFlipped() );
        BOOST_CHECK_EQUAL( part.corners.size(), static_cast<size_t>( placed.COutline( 0 ).PointCount() ) );

        for( const VECTOR2I& corner : placed.COutline( 0 ).CPoints() )
        {
            const VECTOR2D expected( pcbIUScale.IUTomm( corner.x ), -pcbIUScale.IUTomm( corner.y ) );
            const bool     isFound = std::any_of( part.corners.begin(), part.corners.end(),
                                                  [&]( const VECTOR2D& aPoint )
                                                  {
                                                  return ( aPoint - expected ).EuclideanNorm() < 0.001;
                                                  } );

            BOOST_CHECK_MESSAGE( isFound, "corner " << expected.x << ", " << expected.y << " is not covered" );
        }
    }
}

} // namespace


BOOST_AUTO_TEST_SUITE( IdfExport )


BOOST_AUTO_TEST_CASE( FootprintCutoutIsExported )
{
    const std::string sourceBoard = KI_TEST::GetPcbnewTestDataDir() + "issue5854.kicad_pcb";
    BOOST_REQUIRE_MESSAGE( std::filesystem::exists( sourceBoard ), "Missing test board " << sourceBoard );

    std::unique_ptr<BOARD> board = KI_TEST::RequireBoardFromPcbnewQAData( "issue5854.kicad_pcb" );

    KI_TEST::SCOPED_TEMP_DIR outDir( wxS( "kicad_idf_cutout_test" ) );

    const std::filesystem::path emnPath = outDir.Path() / "cutout.emn";

    JOB_EXPORT_PCB_IDF job;
    job.m_originMode = IDF_SETTINGS::COORD_ORIGIN::USER;
    FILENAME_RESOLVER  resolver;
    WX_STRING_REPORTER reporter;

    IDF_EXPORTER exporter( board.get(), &resolver, &job, &reporter );

    const bool ok = exporter.Export( KI_TEST::ToWxPath( emnPath ) );

    BOOST_REQUIRE_MESSAGE( ok, "IDF export failed: " << reporter.GetMessages() );
    BOOST_REQUIRE( std::filesystem::exists( emnPath ) );

    const std::map<int, std::vector<VECTOR2D>> loops = ReadBoardOutlineLoops( emnPath );

    // The board perimeter is loop 0; the footprint cutout must add at least one further loop.
    BOOST_CHECK_MESSAGE( loops.count( 0 ) == 1, "Board outline (loop 0) missing from .emn" );
    BOOST_REQUIRE_MESSAGE( loops.count( 1 ) == 1, "Footprint cutout (loop 1) missing from .emn" );

    // The cutout rect's corners must land where the board says they are (mm, Y mirrored),
    // so a reflected or displaced cutout fails even though a loop 1 exists.
    PCB_SHAPE* cutout = GetCutoutShape( board->Footprints().front() );
    BOOST_REQUIRE( cutout->GetShape() == SHAPE_T::RECTANGLE );

    const VECTOR2I start = cutout->GetStart();
    const VECTOR2I end = cutout->GetEnd();

    CheckLoopContainsPoints( loops.at( 1 ), { start, VECTOR2I( end.x, start.y ), end, VECTOR2I( start.x, end.y ) } );
}


// Rotating the footprint by a non-cardinal angle converts its fp_rect cutout to SHAPE_T::POLY
// (EDA_SHAPE::rotate), exercising the polygon branch of the cutout emitter.
BOOST_AUTO_TEST_CASE( RotatedPolygonCutoutIsExported )
{
    const std::string sourceBoard = KI_TEST::GetPcbnewTestDataDir() + "issue5854.kicad_pcb";
    BOOST_REQUIRE_MESSAGE( std::filesystem::exists( sourceBoard ), "Missing test board " << sourceBoard );

    std::unique_ptr<BOARD> board = KI_TEST::RequireBoardFromPcbnewQAData( "issue5854.kicad_pcb" );
    BOOST_REQUIRE( !board->Footprints().empty() );

    FOOTPRINT* footprint = board->Footprints().front();
    footprint->Rotate( footprint->GetPosition(), EDA_ANGLE( 45.0, DEGREES_T ) );

    KI_TEST::SCOPED_TEMP_DIR outDir( wxS( "kicad_idf_poly_cutout_test" ) );

    const std::filesystem::path emnPath = outDir.Path() / "poly_cutout.emn";

    JOB_EXPORT_PCB_IDF job;
    job.m_originMode = IDF_SETTINGS::COORD_ORIGIN::USER;
    FILENAME_RESOLVER  resolver;
    WX_STRING_REPORTER reporter;

    IDF_EXPORTER exporter( board.get(), &resolver, &job, &reporter );

    const bool ok = exporter.Export( KI_TEST::ToWxPath( emnPath ) );

    BOOST_REQUIRE_MESSAGE( ok, "IDF export failed: " << reporter.GetMessages() );
    BOOST_REQUIRE( std::filesystem::exists( emnPath ) );

    const std::map<int, std::vector<VECTOR2D>> loops = ReadBoardOutlineLoops( emnPath );

    BOOST_CHECK_MESSAGE( loops.count( 0 ) == 1, "Board outline (loop 0) missing from .emn" );
    BOOST_REQUIRE_MESSAGE( loops.count( 1 ) == 1, "Rotated polygon cutout (loop 1) missing from .emn" );

    // The rotated cutout is now a POLY; its outline corners must appear in the exported loop
    PCB_SHAPE* cutout = GetCutoutShape( footprint );
    BOOST_REQUIRE( cutout->GetShape() == SHAPE_T::POLY );

    std::vector<VECTOR2I>   corners;
    const SHAPE_LINE_CHAIN& chain = cutout->GetPolyShape().COutline( 0 );

    for( int ii = 0; ii < chain.PointCount(); ++ii )
        corners.push_back( chain.CPoint( ii ) );

    CheckLoopContainsPoints( loops.at( 1 ), corners );
}


// A footprint's bodies each get an outline of their own in the library, placed under the one component (#656)
BOOST_AUTO_TEST_CASE( EveryBodyOfAFootprintIsExported )
{
    BOARD board;

    PCB_SHAPE* edge = new PCB_SHAPE( &board, SHAPE_T::RECTANGLE );
    edge->SetLayer( Edge_Cuts );
    edge->SetStart( VECTOR2I( 0, 0 ) );
    edge->SetEnd( VECTOR2I( pcbIUScale.mmToIU( 50 ), pcbIUScale.mmToIU( 50 ) ) );
    board.Add( edge );

    FOOTPRINT* footprint = new FOOTPRINT( &board );
    footprint->SetReference( wxS( "U7" ) );
    footprint->SetFPID( LIB_ID( wxS( "parts" ), wxS( "two_bodies" ) ) );
    footprint->SetAttributes( FP_SMD );
    footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 20 ), pcbIUScale.mmToIU( 20 ) ) );
    board.Add( footprint );

    for( int side : { 2, 4 } )
    {
        SHAPE_POLY_SET outline;
        const VECTOR2I corner = footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( side ), 0 );

        outline.NewOutline();
        outline.Append( corner );
        outline.Append( corner + VECTOR2I( pcbIUScale.mmToIU( side ), 0 ) );
        outline.Append( corner + VECTOR2I( pcbIUScale.mmToIU( side ), pcbIUScale.mmToIU( side ) ) );
        outline.Append( corner + VECTOR2I( 0, pcbIUScale.mmToIU( side ) ) );

        PCB_3D_BODY* body = new PCB_3D_BODY( footprint );
        body->MutableExtruded()->m_height = pcbIUScale.mmToIU( side + 1 );
        body->MutableExtruded()->m_standoff = pcbIUScale.mmToIU( side / 10.0 );
        body->SetBoardOutline( outline );
        footprint->Add( body, ADD_MODE::APPEND );
    }

    KI_TEST::SCOPED_TEMP_DIR outDir( wxS( "kicad_idf_bodies_test" ) );

    const std::filesystem::path emnPath = outDir.Path() / "bodies.emn";
    std::filesystem::path       empPath = emnPath;
    empPath.replace_extension( ".emp" );

    JOB_EXPORT_PCB_IDF job;
    job.m_originMode = IDF_SETTINGS::COORD_ORIGIN::USER;
    FILENAME_RESOLVER  resolver;
    WX_STRING_REPORTER reporter;

    IDF_EXPORTER exporter( &board, &resolver, &job, &reporter );

    BOOST_REQUIRE_MESSAGE( exporter.Export( KI_TEST::ToWxPath( emnPath ) ), reporter.GetMessages() );

    // The header line of each outline of the library, and the first line of each placement of the board
    std::vector<std::string> outlines;
    std::vector<std::string> placements;
    std::vector<std::string> offsets;

    std::ifstream library( empPath );
    std::string   line;

    while( std::getline( library, line ) )
    {
        if( line.rfind( ".ELECTRICAL", 0 ) == 0 && std::getline( library, line ) )
            outlines.push_back( line );
    }

    std::ifstream boardFile( emnPath );
    bool          isPlacement = false;

    while( std::getline( boardFile, line ) )
    {
        if( line.rfind( ".PLACEMENT", 0 ) == 0 )
            isPlacement = true;
        else if( line.rfind( ".END_PLACEMENT", 0 ) == 0 )
            isPlacement = false;
        else if( isPlacement && line.find( "U7" ) != std::string::npos && std::getline( boardFile, line ) )
            offsets.push_back( line );
    }

    BOOST_REQUIRE_EQUAL( outlines.size(), 2u );
    BOOST_REQUIRE_EQUAL( offsets.size(), 2u );

    std::sort( outlines.begin(), outlines.end() );
    std::sort( offsets.begin(), offsets.end() );

    auto contains = []( const std::string& aLine, const char* aText )
    {
        return aLine.find( aText ) != std::string::npos;
    };

    BOOST_CHECK_MESSAGE( contains( outlines[0], "two_bodies\"" ) && contains( outlines[0], "3.000" ), outlines[0] );
    BOOST_CHECK_MESSAGE( contains( outlines[1], "two_bodies#2\"" ) && contains( outlines[1], "5.000" ), outlines[1] );
    BOOST_CHECK_MESSAGE( contains( offsets[0], " 0.200" ), offsets[0] );
    BOOST_CHECK_MESSAGE( contains( offsets[1], " 0.400" ), offsets[1] );
}


// A part on the bottom is flipped about its own Y axis and then turned (IDF 3.0, section 3.12), so read back it must
// cover the board where STEP export puts it; an outline without symmetry shows a mirrored or turned one (#1350).
// Rotation, scale and offset are about the footprint (#1345).
BOOST_AUTO_TEST_CASE( BodiesLandWhereStepExportPutsThem )
{
    BOARD board;
    AddBoardEdge( board );

    std::vector<const FOOTPRINT*> footprints;

    for( bool isTransformed : { false, true } )
    {
        for( bool isBottom : { false, true } )
        {
            const int  index = static_cast<int>( footprints.size() );
            FOOTPRINT* footprint = AddPart( board, wxString::Format( wxS( "U%d" ), index + 1 ), wxS( "part" ),
                                            VECTOR2I( pcbIUScale.mmToIU( 20 + 12 * index ), pcbIUScale.mmToIU( 40 ) ),
                                            LopsidedOutline(), isBottom, 70.0 );

            if( isTransformed )
            {
                EXTRUDED_3D_BODY* body = footprint->GetBody()->MutableExtruded();
                body->m_rotation.z = 30.0;
                body->m_scale = VECTOR3D( 2.0, 0.5, 1.0 );
                body->m_offset = VECTOR3D( 0.5, -0.25, 0.0 );
            }

            footprints.push_back( footprint );
        }
    }

    const EXPORTED exported = Export( board );

    for( const FOOTPRINT* footprint : footprints )
        CheckPlacedAsStep( exported, footprint );
}


// The library has one entry for a part, and another for each footprint of the same name and value whose outline or
// height differs (#1350)
BOOST_AUTO_TEST_CASE( OnlyEqualOutlinesShareAnEntry )
{
    BOARD board;
    AddBoardEdge( board );

    std::vector<const FOOTPRINT*> footprints;
    int                           count = 0;

    auto add = [&]( const wxString& aPart, const std::vector<VECTOR2I>& aOutline, bool aIsBottom )
    {
        const VECTOR2I position( pcbIUScale.mmToIU( 10 + 12 * ( count % 6 ) ),
                                 pcbIUScale.mmToIU( 10 + 12 * ( count / 6 ) ) );
        FOOTPRINT* footprint = AddPart( board, wxString::Format( wxS( "U%d" ), count + 1 ), aPart, position, aOutline,
                                        aIsBottom, 37.0 * count );
        count++;
        footprints.push_back( footprint );
        return footprint;
    };

    // The same part ten times, turned and on either side: one entry
    for( int ii = 0; ii < 10; ii++ )
        add( wxS( "same" ), LopsidedOutline(), ii % 2 == 1 );

    // And once more with a corner off by less than curves are drawn to
    std::vector<VECTOR2I> nearly = LopsidedOutline();
    nearly[2].x += pcbIUScale.mmToIU( 0.0005 );
    add( wxS( "same" ), nearly, false );

    // A round courtyard, which is drawn with different points at each angle: one entry
    for( int ii = 0; ii < 3; ii++ )
    {
        FOOTPRINT* footprint = add( wxS( "round" ), {}, ii == 2 );
        PCB_SHAPE* circle = new PCB_SHAPE( footprint, SHAPE_T::CIRCLE );

        circle->SetLayer( footprint->IsFlipped() ? B_CrtYd : F_CrtYd );
        circle->SetCenter( footprint->GetPosition() );
        circle->SetEnd( footprint->GetPosition() + VECTOR2I( pcbIUScale.mmToIU( 3 ), 0 ) );
        circle->SetWidth( pcbIUScale.mmToIU( 0.05 ) );
        footprint->Add( circle, ADD_MODE::APPEND );
        footprint->BuildCourtyardCaches();
    }

    // One name and value: as drawn, twice with a corner moved, and once taller
    std::vector<VECTOR2I> edited = LopsidedOutline();
    edited[2].x += pcbIUScale.mmToIU( 0.5 );

    add( wxS( "edited" ), LopsidedOutline(), false );
    add( wxS( "edited" ), edited, false );
    add( wxS( "edited" ), edited, true );
    add( wxS( "edited" ), LopsidedOutline(), false )->GetBody()->MutableExtruded()->m_height = pcbIUScale.mmToIU( 4 );

    const EXPORTED exported = Export( board );

    BOOST_CHECK_EQUAL( exported.EntriesOf( "same" ), 1 );
    BOOST_CHECK_EQUAL( exported.EntriesOf( "round" ), 1 );
    BOOST_CHECK_EQUAL( exported.EntriesOf( "edited" ), 3 );

    for( const FOOTPRINT* footprint : footprints )
    {
        if( footprint->GetValue() != wxS( "round" ) )
            CheckPlacedAsStep( exported, footprint );
    }
}


// A footprint's own IDF model, read back, covers the board where STEP export puts that model: its offset is about the
// footprint and its rotation clockwise, on either side (#1354)
BOOST_AUTO_TEST_CASE( IdfModelsLandWhereStepExportPutsThem )
{
    KI_TEST::SCOPED_TEMP_DIR modelDir( wxS( "kicad_idf_model_test" ) );

    // An outline with no symmetry, in the model's own millimeters
    const std::vector<VECTOR2D> model = { { 0, 0 }, { 4, 0 }, { 4, 1 }, { 1, 3 } };
    const std::filesystem::path modelPath = modelDir.Path() / "lopsided.idf";

    {
        std::ofstream file( modelPath );

        file << ".ELECTRICAL\n\"lopsided\" \"lopsided\" MM 1.0\n";

        for( const VECTOR2D& corner : model )
            file << "0 " << corner.x << " " << corner.y << " 0\n";

        file << "0 0 0 0\n.END_ELECTRICAL\n";
    }

    BOARD board;
    AddBoardEdge( board );

    std::vector<const FOOTPRINT*> footprints;

    for( bool isBottom : { false, true } )
    {
        for( double degrees : { 0.0, 37.0 } )
        {
            for( double turn : { 0.0, 30.0 } )
            {
                const int  index = static_cast<int>( footprints.size() );
                FOOTPRINT* footprint = new FOOTPRINT( &board );

                footprint->SetReference( wxString::Format( wxS( "M%d" ), index + 1 ) );
                footprint->SetAttributes( FP_SMD );
                footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 + 10 * index ), pcbIUScale.mmToIU( 30 ) ) );
                board.Add( footprint );

                if( isBottom )
                    footprint->Flip( footprint->GetPosition(), FLIP_DIRECTION::TOP_BOTTOM );

                footprint->SetOrientation( EDA_ANGLE( degrees, DEGREES_T ) );

                FP_3DMODEL fpModel;
                fpModel.m_Filename = KI_TEST::ToWxPath( modelPath );
                fpModel.m_Offset = VECTOR3D( 2.0, 1.0, 0.0 );
                fpModel.m_Rotation = VECTOR3D( 0.0, 0.0, turn );
                footprint->Models().push_back( fpModel );
                footprints.push_back( footprint );
            }
        }
    }

    const EXPORTED exported = Export( board );

    NULL_REPORTER  reporter;
    STEP_PCB_MODEL step( wxS( "test" ), &reporter );

    for( const FOOTPRINT* footprint : footprints )
    {
        const std::string reference = footprint->GetReference().ToStdString();
        const FP_3DMODEL& fpModel = footprint->Models().front();

        BOOST_TEST_CONTEXT( reference << ( footprint->IsFlipped() ? " bottom, " : " top, " )
                                      << footprint->GetOrientation().AsDegrees() << " degrees, model turned "
                                      << fpModel.m_Rotation.z )
        {
            VECTOR3D rotation = fpModel.m_Rotation; // degrees, and getModelLocation() takes radians
            rotation *= M_PI;
            rotation /= 180.0;

            TopLoc_Location location;
            const VECTOR2D  position( pcbIUScale.IUTomm( footprint->GetPosition().x ),
                                      pcbIUScale.IUTomm( footprint->GetPosition().y ) );

            BOOST_REQUIRE( step.getModelLocation( footprint->IsFlipped(), position,
                                                  footprint->GetOrientation().AsRadians(), fpModel.m_Offset, rotation,
                                                  location ) );

            BOOST_REQUIRE( exported.parts.contains( reference ) );
            const EXPORTED::PART& part = exported.parts.at( reference );

            BOOST_CHECK_EQUAL( part.isBottom, footprint->IsFlipped() );

            for( const VECTOR2D& corner : model )
            {
                const gp_Pnt   placed = gp_Pnt( corner.x, corner.y, 0.0 ).Transformed( location.Transformation() );
                const VECTOR2D expected( placed.X(), placed.Y() );
                const bool     isFound = std::any_of( part.corners.begin(), part.corners.end(),
                                                      [&]( const VECTOR2D& aPoint )
                                                      {
                                                      return ( aPoint - expected ).EuclideanNorm() < 0.001;
                                                      } );

                BOOST_CHECK_MESSAGE( isFound, "corner " << expected.x << ", " << expected.y << " is not covered" );
            }
        }
    }
}


// IDF places a part by a position, a turn about Z and a side: what else a model has is left out, and said to be (#1356)
BOOST_AUTO_TEST_CASE( LeftOutTiltAndScaleAreReported )
{
    KI_TEST::SCOPED_TEMP_DIR modelDir( wxS( "kicad_idf_warning_test" ) );

    const std::filesystem::path modelPath = modelDir.Path() / "box.idf";

    std::ofstream( modelPath ) << ".ELECTRICAL\n\"box\" \"box\" MM 1.0\n0 0 0 0\n0 4 0 0\n0 4 1 0\n0 0 0 0\n"
                                  ".END_ELECTRICAL\n";

    BOARD board;
    AddBoardEdge( board );

    auto add = [&]( const wxString& aReference, const VECTOR3D& aRotation, const VECTOR3D& aScale )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &board );
        footprint->SetReference( aReference );
        footprint->SetAttributes( FP_SMD );
        footprint->SetPosition( VECTOR2I( pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( 10 ) ) );
        board.Add( footprint );

        FP_3DMODEL model;
        model.m_Filename = KI_TEST::ToWxPath( modelPath );
        model.m_Rotation = aRotation;
        model.m_Scale = aScale;
        footprint->Models().push_back( model );
    };

    add( wxS( "plain" ), VECTOR3D( 0, 0, 30 ), VECTOR3D( 1, 1, 1 ) );
    add( wxS( "tiltedX" ), VECTOR3D( 90, 0, 0 ), VECTOR3D( 1, 1, 1 ) );
    add( wxS( "tiltedY" ), VECTOR3D( 0, 45, 0 ), VECTOR3D( 1, 1, 1 ) );
    add( wxS( "scaled" ), VECTOR3D( 0, 0, 0 ), VECTOR3D( 1, 1, 2 ) );
    add( wxS( "both" ), VECTOR3D( 10, 0, 0 ), VECTOR3D( 0.5, 1, 1 ) );

    const wxString messages = Export( board ).messages;

    auto warnings = [&]( const wxString& aFootprint, const wxString& aLeftOut )
    {
        const wxString line =
                wxString::Format( wxS( "Footprint %s: IDF leaves out the model's %s" ), aFootprint, aLeftOut );
        int count = 0;

        for( size_t at = messages.find( line ); at != wxString::npos; at = messages.find( line, at + 1 ) )
            count++;

        return count;
    };

    BOOST_TEST_CONTEXT( messages.ToStdString() )
    {
        BOOST_CHECK( !messages.Contains( wxS( "Footprint plain: IDF leaves out" ) ) );
        BOOST_CHECK_EQUAL( warnings( wxS( "tiltedX" ), wxS( "rotation about X or Y" ) ), 1 );
        BOOST_CHECK_EQUAL( warnings( wxS( "tiltedY" ), wxS( "rotation about X or Y" ) ), 1 );
        BOOST_CHECK_EQUAL( warnings( wxS( "scaled" ), wxS( "scale" ) ), 1 );
        BOOST_CHECK_EQUAL( warnings( wxS( "both" ), wxS( "rotation about X or Y" ) ), 1 );
        BOOST_CHECK_EQUAL( warnings( wxS( "both" ), wxS( "scale" ) ), 1 );
    }
}


BOOST_AUTO_TEST_SUITE_END()

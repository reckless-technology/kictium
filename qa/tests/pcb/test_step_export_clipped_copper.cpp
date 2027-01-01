/*
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

// Copper cut to the board outline must still make a solid in the STEP export

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <qa_utils/file_utils.h>

#include <board.h>
#include <exporters/step/exporter_step.h>
#include <gestfich.h>
#include <pcb_shape.h>
#include <reporter.h>
#include <zone.h>

// After the board's headers: OpenCASCADE's leave out a part of windows.h which the thread pool needs
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Reader.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Shape.hxx>


BOOST_AUTO_TEST_SUITE( StepExportClippedCopper )


// The cut rounds each crossing to the nearest nanometer, and here leaves two stretches of the copper's outline a
// fraction of a nanometer apart, which OpenCASCADE takes for one edge
BOOST_AUTO_TEST_CASE( CopperPinchedByTheCutToTheOutline )
{
    constexpr int MILLIMETER = 1000000;
    constexpr int EDGE = 10 * MILLIMETER; // the board's lower edge, to within a few nanometers

    BOARD      board;
    PCB_SHAPE* outline = new PCB_SHAPE( &board, SHAPE_T::POLY );

    outline->SetLayer( Edge_Cuts );
    outline->SetWidth( MILLIMETER / 10 );
    outline->SetPolyPoints( { { 0, 0 },
                              { 30 * MILLIMETER, 0 },
                              { 30 * MILLIMETER, EDGE - 1 },
                              { 20 * MILLIMETER, EDGE - 3 },
                              { 14 * MILLIMETER + 1, EDGE - 3 },
                              { 14 * MILLIMETER, EDGE + 2 },
                              { 14 * MILLIMETER, EDGE },
                              { 0, EDGE + 3 } } );
    board.Add( outline );

    SHAPE_POLY_SET fill;
    fill.NewOutline();
    fill.Append( 5 * MILLIMETER, 5 * MILLIMETER );
    fill.Append( 25 * MILLIMETER, 5 * MILLIMETER );
    fill.Append( 25 * MILLIMETER, EDGE );
    fill.Append( 5 * MILLIMETER, EDGE + 2 );

    ZONE* zone = new ZONE( &board );
    zone->SetLayer( F_Cu );
    zone->AddPolygon( fill.COutline( 0 ) );
    zone->SetFilledPolysList( F_Cu, fill );
    zone->SetIsFilled( true );
    board.Add( zone );

    KI_TEST::SCOPED_TEMP_DIR workDir( wxS( "step_clipped_copper" ) );

    EXPORTER_STEP_PARAMS params;
    params.m_ExportZones = true;
    params.m_ExportBoardBody = false;
    params.m_Overwrite = true;

    WX_STRING_REPORTER reporter;
    EXPORTER_STEP      exporter( &board, params, &reporter );
    exporter.m_outputFile = FromFsPath( workDir.Path() / "export.step" );

    BOOST_CHECK_MESSAGE( exporter.Export(), reporter.GetMessages() );
    BOOST_CHECK_MESSAGE( !reporter.GetMessages().Contains( wxS( "Could not add" ) ), reporter.GetMessages() );

    STEPControl_Reader reader;
    BOOST_REQUIRE( reader.ReadFile( ( workDir.Path() / "export.step" ).string().c_str() ) == IFSelect_RetDone );
    reader.TransferRoots();

    int solids = 0;

    for( TopExp_Explorer it( reader.OneShape(), TopAbs_SOLID ); it.More(); it.Next() )
    {
        ++solids;
        BOOST_CHECK( BRepCheck_Analyzer( it.Current() ).IsValid() );
    }

    BOOST_CHECK_GE( solids, 1 );
}


BOOST_AUTO_TEST_SUITE_END()

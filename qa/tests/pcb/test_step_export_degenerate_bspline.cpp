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

#include <fstream>
#include <map>

#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb_utils/board_test_utils.h>

#include <board.h>
#include <gestfich.h>
#include <reporter.h>
#include <settings/settings_manager.h>
#include <exporters/step/exporter_step.h>

#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Reader.hxx>
#include <StepGeom_BSplineCurve.hxx>
#include <TCollection_HAsciiString.hxx>
#include <step_curve_mend.h>
#include <TopExp_Explorer.hxx>


BOOST_AUTO_TEST_SUITE( StepExportDegenerateBSpline )


// The reader would make a curve periodic which the file calls closed, and read outside its arrays if the curve has too
// few poles for that (#1375).  The first curve is the one of the model of issue20479, on two of its points.
BOOST_AUTO_TEST_CASE( AShortClosedCurveIsNotMadePeriodic )
{
    KI_TEST::SCOPED_TEMP_DIR    dir( wxS( "qa_step_curve_mend" ) );
    const std::filesystem::path path = dir.Path() / "curves.step";

    std::ofstream( path ) << "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION((''),'2;1');\n"
                             "FILE_NAME('','',(''),(''),'','','');\nFILE_SCHEMA(('AUTOMOTIVE_DESIGN'));\nENDSEC;\n"
                             "DATA;\n"
                             "#1=CARTESIAN_POINT('',(0.,0.,0.));\n"
                             "#2=CARTESIAN_POINT('',(1.,0.,0.));\n"
                             "#3=B_SPLINE_CURVE_WITH_KNOTS('short',3,(#1,#2,#1,#2,#1),.UNSPECIFIED.,.T.,.F.,"
                             "(1,1,1,1,1,1,1,1,1),(0.,1.,2.,3.,4.,5.,6.,7.,8.),.UNSPECIFIED.);\n"
                             "#4=UNIFORM_CURVE('short uniform',3,(#1,#2,#1,#2,#1),.UNSPECIFIED.,.T.,.F.);\n"
                             "#5=B_SPLINE_CURVE_WITH_KNOTS('long enough',3,(#1,#2,#1,#2,#1,#2,#1),.UNSPECIFIED.,.T.,"
                             ".F.,(1,1,1,1,1,1,1,1,1,1,1),(0.,1.,2.,3.,4.,5.,6.,7.,8.,9.,10.),.UNSPECIFIED.);\n"
                             "#6=QUASI_UNIFORM_CURVE('full ends',3,(#1,#2,#2,#1),.UNSPECIFIED.,.T.,.F.);\n"
                             "ENDSEC;\nEND-ISO-10303-21;\n";

    STEPControl_Reader reader;
    BOOST_REQUIRE( reader.ReadFile( path.string().c_str() ) == IFSelect_RetDone );

    BOOST_CHECK_EQUAL( STEP_CURVE_MEND::Mend( reader.StepModel() ), 2 );

    std::map<std::string, bool> isClosed;

    for( int i = 1; i <= reader.StepModel()->NbEntities(); ++i )
    {
        auto curve = Handle( StepGeom_BSplineCurve )::DownCast( reader.StepModel()->Value( i ) );

        if( !curve.IsNull() )
            isClosed[curve->Name()->ToCString()] = curve->ClosedCurve() != StepData_LFalse;
    }

    const std::map<std::string, bool> expected = {
        { "full ends", true }, { "long enough", true }, { "short", false }, { "short uniform", false }
    };

    BOOST_CHECK( isClosed == expected );
}


// Issue 20479, the embedded model holds a closed degree-3 B-spline with only two poles, which OCC reads and cannot
// write. The expected figures are those of the embedded model read by itself
BOOST_AUTO_TEST_CASE( DegeneratePeriodicBSplineExports )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "issue20479/WE_IC_LED", board );
    BOOST_REQUIRE( board );

    KI_TEST::SCOPED_TEMP_DIR workDir( wxS( "step_issue20479" ) );

    // An unoptimized export writes pcurves as well
    for( bool isOptimized : { false, true } )
    {
        BOOST_TEST_CONTEXT( "optimized " << isOptimized )
        {
            EXPORTER_STEP_PARAMS params;
            params.m_OptimizeStep = isOptimized;
            params.m_ExportBoardBody = false;
            params.m_Overwrite = true;

            WX_STRING_REPORTER reporter;
            EXPORTER_STEP      exporter( board.get(), params, &reporter );
            exporter.m_outputFile = FromFsPath( workDir.Path() / "export.step" );

            BOOST_CHECK( exporter.Export() );

            // Only the repair's own warning: OCC 8 also warns that its healing gave up on this curve while reading it
            BOOST_CHECK_MESSAGE( !reporter.GetMessages().Contains( wxS( "Cannot repair" ) ), reporter.GetMessages() );

            STEPControl_Reader reader;
            BOOST_REQUIRE( reader.ReadFile( ( workDir.Path() / "export.step" ).string().c_str() ) == IFSelect_RetDone );
            reader.TransferRoots();
            const TopoDS_Shape shape = reader.OneShape();

            int faces = 0;

            for( TopExp_Explorer it( shape, TopAbs_FACE ); it.More(); it.Next() )
                ++faces;

            GProp_GProps volume;
            GProp_GProps area;
            BRepGProp::VolumeProperties( shape, volume );
            BRepGProp::SurfaceProperties( shape, area );

            Bnd_Box box;
            BRepBndLib::AddOptimal( shape, box, false, false );
            double xMin, yMin, zMin, xMax, yMax, zMax;
            box.Get( xMin, yMin, zMin, xMax, yMax, zMax );

            // Without a repair the faces on the degenerate curve are left out of the file without a word
            BOOST_CHECK_EQUAL( faces, 290 );
            BOOST_CHECK_SMALL( volume.Mass() - 3.15461, 1e-4 );
            BOOST_CHECK_SMALL( area.Mass() - 29.47094, 1e-4 );
            BOOST_CHECK_SMALL( xMax - xMin - 3.2, 1e-3 );
            BOOST_CHECK_SMALL( yMax - yMin - 1.5, 1e-3 );
            BOOST_CHECK_SMALL( zMax - zMin - 1.0, 1e-3 );

            int invalidSolids = 0;

            for( TopExp_Explorer it( shape, TopAbs_SOLID ); it.More(); it.Next() )
                invalidSolids += !BRepCheck_Analyzer( it.Current() ).IsValid();

            // The model itself reads with one invalid solid
            BOOST_CHECK_LE( invalidSolids, 1 );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

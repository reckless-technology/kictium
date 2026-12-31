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
#include <TopExp_Explorer.hxx>


BOOST_AUTO_TEST_SUITE( StepExportDegenerateBSpline )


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

/*
 * This file is part of Kictium, a fork of KiCad.
 *
 * Copyright (C) 2027 Jonny Reckless <jonny@recklesstechnology.com>
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// Arcs, curves and elliptical arcs on a board: their line endings when mirrored and their hatched fills (#1320)

#include <boost/test/unit_test.hpp>
#include <qa_utils/drawing_recorder.h>
#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <board.h>
#include <pcb_io/kicad_sexpr/pcb_io_kicad_sexpr.h>
#include <pcb_painter.h>
#include <pcb_plot_params.h>
#include <pcb_shape.h>
#include <pcbplot.h>
#include <plotters/plotter_gerber.h>
#include <plotters/plotters_pslike.h>

#include <wx/ffile.h>


namespace
{

const int RADIUS = pcbIUScale.mmToIU( 10 );
const int TOLERANCE = pcbIUScale.mmToIU( 0.002 );


std::unique_ptr<PCB_SHAPE> makeShape( BOARD& aBoard, SHAPE_T aType, PCB_LAYER_ID aLayer )
{
    std::unique_ptr<PCB_SHAPE> shape = std::make_unique<PCB_SHAPE>( &aBoard, aType );

    shape->SetLayer( aLayer );
    shape->SetStroke( STROKE_PARAMS( pcbIUScale.mmToIU( 0.2 ), LINE_STYLE::SOLID ) );

    if( aType == SHAPE_T::ARC )
    {
        shape->SetArcGeometry( VECTOR2I( RADIUS, 0 ),
                               VECTOR2I( KiROUND( RADIUS * 0.7071067 ), KiROUND( RADIUS * 0.7071067 ) ),
                               VECTOR2I( 0, RADIUS ) );
    }
    else if( aType == SHAPE_T::BEZIER )
    {
        shape->SetStart( VECTOR2I( 0, 0 ) );
        shape->SetBezierC1( VECTOR2I( 0, RADIUS ) );
        shape->SetBezierC2( VECTOR2I( RADIUS, RADIUS ) );
        shape->SetEnd( VECTOR2I( RADIUS, 0 ) );
        shape->RebuildBezierToSegmentsPointsList( pcbIUScale.mmToIU( 0.005 ) );
    }
    else
    {
        shape->SetEllipseMajorRadius( RADIUS );
        shape->SetEllipseMinorRadius( RADIUS / 2 );
        shape->SetEllipseStartAngle( ANGLE_0 );
        shape->SetEllipseEndAngle( ANGLE_180 );
    }

    return shape;
}


struct DRAWING
{
    std::vector<std::vector<VECTOR2I>> m_polygons;
    std::vector<SEG>                   m_lines;
};


DRAWING canvas( const PCB_SHAPE& aShape )
{
    KIGFX::GAL_DISPLAY_OPTIONS options;
    KI_TEST::DRAWING_GAL       gal( options );
    KIGFX::PCB_PAINTER         painter( &gal, FRAME_PCB_EDITOR );

    painter.Draw( &aShape, aShape.GetLayer() );
    return { gal.m_polygons, gal.m_lines };
}


std::vector<std::vector<VECTOR2I>> plot( BOARD& aBoard, const PCB_SHAPE& aShape )
{
    KI_TEST::DRAWING_PLOTTER plotter;
    PCB_PLOT_PARAMS          params;
    BRDITEMS_PLOTTER         itemPlotter( &plotter, &aBoard, params );

    itemPlotter.SetLayerSet( aShape.GetLayerSet() );
    itemPlotter.PlotShape( &aShape );
    return plotter.m_polygons;
}


/// The shape as it comes back from a saved board
std::unique_ptr<PCB_SHAPE> savedAndLoaded( const PCB_SHAPE& aShape )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_arc_board" ) );
    const wxString           path = wxString::FromUTF8( ( dir.Path() / "arc.kicad_pcb" ).string() );

    BOARD board;
    board.Add( static_cast<BOARD_ITEM*>( aShape.Clone() ) );

    PCB_IO_KICAD_SEXPR io;
    io.SaveBoard( path, board );

    const std::unique_ptr<BOARD> loaded( io.LoadBoard( path ) );

    BOOST_REQUIRE( loaded && loaded->Drawings().size() == 1 );

    PCB_SHAPE* shape = static_cast<PCB_SHAPE*>( loaded->Drawings().front()->Clone() );
    shape->SetParent( nullptr );

    return std::unique_ptr<PCB_SHAPE>( shape );
}


std::vector<VECTOR2I> reflected( std::vector<VECTOR2I> aPoints, const SEG& aAxis )
{
    for( VECTOR2I& point : aPoints )
        point = aAxis.ReflectPoint( point );

    return aPoints;
}

} // namespace


BOOST_AUTO_TEST_SUITE( PcbArcShapes )


// Flipping and mirroring move each line ending with its point, on the canvas, in a plot and in the saved file
BOOST_AUTO_TEST_CASE( MirroredArcsKeepTheirEndings )
{
    BOARD board;

    const SEG vertical( { 0, -RADIUS }, { 0, RADIUS } );
    const SEG horizontal( { -RADIUS, 0 }, { RADIUS, 0 } );
    const SEG diagonal( { 0, 0 }, { RADIUS, RADIUS } );

    struct OPERATION
    {
        std::string                       m_name;
        SEG                               m_axis;
        std::function<void( PCB_SHAPE& )> m_apply;
    };

    const std::vector<OPERATION> operations = {
        { "flip left to right", vertical,
          []( PCB_SHAPE& s )
          {
              s.Flip( { 0, 0 }, FLIP_DIRECTION::LEFT_RIGHT );
          } },
        { "flip top to bottom", horizontal,
          []( PCB_SHAPE& s )
          {
              s.Flip( { 0, 0 }, FLIP_DIRECTION::TOP_BOTTOM );
          } },
        { "mirror left to right", vertical,
          []( PCB_SHAPE& s )
          {
              s.Mirror( { 0, 0 }, FLIP_DIRECTION::LEFT_RIGHT );
          } },
        { "mirror about a diagonal", diagonal,
          [&]( PCB_SHAPE& s )
          {
              s.Mirror( diagonal );
          } },
    };

    for( SHAPE_T type : { SHAPE_T::ARC, SHAPE_T::ELLIPSE_ARC } )
    {
        for( const OPERATION& operation : operations )
        {
            BOOST_TEST_CONTEXT( "shape " << static_cast<int>( type ) << ", " << operation.m_name )
            {
                std::unique_ptr<PCB_SHAPE> shape = makeShape( board, type, F_SilkS );
                shape->SetStartEndingStyle( LINE_ENDING_STYLE::ARROW );
                shape->SetEndEndingStyle( LINE_ENDING_STYLE::SQUARE );

                const std::vector<VECTOR2I> onCanvas = KI_TEST::endingCorners( canvas( *shape ).m_polygons );
                const std::vector<VECTOR2I> plotted = KI_TEST::endingCorners( plot( board, *shape ) );
                const std::vector<VECTOR2I> saved =
                        KI_TEST::endingCorners( canvas( *savedAndLoaded( *shape ) ).m_polygons );

                BOOST_REQUIRE( !onCanvas.empty() );
                BOOST_REQUIRE( !plotted.empty() );

                operation.m_apply( *shape );

                BOOST_CHECK( KI_TEST::samePoints( KI_TEST::endingCorners( canvas( *shape ).m_polygons ),
                                                  reflected( onCanvas, operation.m_axis ), TOLERANCE ) );
                BOOST_CHECK( KI_TEST::samePoints( KI_TEST::endingCorners( plot( board, *shape ) ),
                                                  reflected( plotted, operation.m_axis ), TOLERANCE ) );
                BOOST_CHECK(
                        KI_TEST::samePoints( KI_TEST::endingCorners( canvas( *savedAndLoaded( *shape ) ).m_polygons ),
                                             reflected( saved, operation.m_axis ), TOLERANCE ) );
            }
        }
    }
}


BOOST_AUTO_TEST_CASE( HatchedArcsAndCurvesAreDrawnAndPlotted )
{
    BOARD board;

    for( SHAPE_T type : { SHAPE_T::ARC, SHAPE_T::BEZIER, SHAPE_T::ELLIPSE_ARC } )
    {
        BOOST_TEST_CONTEXT( "shape " << static_cast<int>( type ) )
        {
            std::unique_ptr<PCB_SHAPE> shape = makeShape( board, type, F_Cu );

            const size_t plain = plot( board, *shape ).size();

            shape->SetFillMode( FILL_T::HATCH );

            BOOST_CHECK( !canvas( *shape ).m_lines.empty() );
            BOOST_CHECK_GT( plot( board, *shape ).size(), plain );

            // The copper of the fill, in a Gerber file
            KI_TEST::SCOPED_TEMP_DIR dir( wxS( "qa_hatched_gerber" ) );
            const wxString           path = wxString::FromUTF8( ( dir.Path() / "hatch.gbr" ).string() );

            GERBER_PLOTTER  gerber;
            PCB_PLOT_PARAMS params;
            params.SetFormat( PLOT_FORMAT::GERBER );

            gerber.SetViewport( { 0, 0 }, pcbIUScale.IU_PER_MILS / 10, 1.0, false );
            BOOST_REQUIRE( gerber.OpenFile( path ) );
            BOOST_REQUIRE( gerber.StartPlot( wxS( "1" ) ) );

            BRDITEMS_PLOTTER itemPlotter( &gerber, &board, params );
            itemPlotter.SetLayerSet( shape->GetLayerSet() );
            itemPlotter.PlotShape( shape.get() );
            gerber.EndPlot();

            wxString text;
            wxFFile  file( path, wxS( "rb" ) );

            BOOST_REQUIRE( file.ReadAll( &text ) );
            BOOST_CHECK( text.Contains( wxS( "G36*" ) ) );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

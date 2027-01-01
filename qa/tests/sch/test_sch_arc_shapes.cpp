/*
 * This file is part of Kictium, a fork of KiCad.
 *
 * Copyright (C) 2027 Jonny Reckless <jonny@recklesstechnology.com>
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

// Arcs, curves and elliptical arcs in a schematic: their line endings when mirrored and their hatched fills (#1320)

#include <boost/test/unit_test.hpp>
#include <qa_utils/drawing_recorder.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <lib_symbol.h>
#include <richio.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <sch_painter.h>
#include <sch_plotter.h>
#include <sch_render_settings.h>
#include <sch_shape.h>


namespace
{

const int RADIUS = schIUScale.mmToIU( 10 );


std::unique_ptr<SCH_SHAPE> makeArc()
{
    std::unique_ptr<SCH_SHAPE> arc = std::make_unique<SCH_SHAPE>( SHAPE_T::ARC, LAYER_DEVICE );

    arc->SetArcGeometry( VECTOR2I( RADIUS, 0 ),
                         VECTOR2I( KiROUND( RADIUS * 0.7071067 ), KiROUND( RADIUS * 0.7071067 ) ),
                         VECTOR2I( 0, RADIUS ) );
    arc->SetStroke( STROKE_PARAMS( schIUScale.mmToIU( 0.25 ), LINE_STYLE::SOLID ) );
    arc->SetStartEndingStyle( LINE_ENDING_STYLE::ARROW );
    arc->SetEndEndingStyle( LINE_ENDING_STYLE::SQUARE );
    return arc;
}


std::vector<VECTOR2I> canvasEndings( const SCH_SHAPE& aShape )
{
    KIGFX::GAL_DISPLAY_OPTIONS options;
    KI_TEST::DRAWING_GAL       gal( options );
    KIGFX::SCH_PAINTER         painter( &gal );

    painter.Draw( &aShape, LAYER_DEVICE );
    return KI_TEST::endingCorners( gal.m_polygons );
}


std::vector<std::vector<VECTOR2I>> plot( const SCH_SHAPE& aShape, const TRANSFORM& aTransform, bool aBackground )
{
    SCH_RENDER_SETTINGS settings;
    settings.m_Transform = aTransform;

    KI_TEST::DRAWING_PLOTTER plotter;
    SCH_PLOT_OPTS            options;

    plotter.SetRenderSettings( &settings );
    const_cast<SCH_SHAPE&>( aShape ).Plot( &plotter, aBackground, options, 0, 0, VECTOR2I( 0, 0 ), false );
    return plotter.m_polygons;
}


std::vector<VECTOR2I> plotEndings( const SCH_SHAPE& aShape, const TRANSFORM& aTransform = TRANSFORM( 1, 0, 0, 1 ) )
{
    return KI_TEST::endingCorners( plot( aShape, aTransform, false ) );
}


/// The shape as it comes back from a saved symbol
std::unique_ptr<SCH_SHAPE> savedAndLoaded( const SCH_SHAPE& aShape )
{
    LIB_SYMBOL symbol( wxS( "shapes" ) );
    symbol.AddDrawItem( static_cast<SCH_SHAPE*>( aShape.Clone() ) );

    STRING_FORMATTER formatter;
    SCH_IO_KICAD_SEXPR::FormatLibSymbol( &symbol, formatter );

    std::string                 text = formatter.GetString();
    std::vector<LIB_SYMBOL*>    loaded = SCH_IO_KICAD_SEXPR::ParseLibSymbols( text, "test" );
    std::unique_ptr<LIB_SYMBOL> first( loaded.empty() ? nullptr : loaded.front() );
    std::unique_ptr<SCH_SHAPE>  shape;

    BOOST_REQUIRE( first );

    for( SCH_ITEM& item : first->GetDrawItems() )
    {
        if( item.Type() == SCH_SHAPE_T )
            shape.reset( static_cast<SCH_SHAPE*>( item.Clone() ) );
    }

    BOOST_REQUIRE( shape );
    return shape;
}


std::vector<VECTOR2I> mirrored( std::vector<VECTOR2I> aPoints, bool aIsLeftToRight )
{
    for( VECTOR2I& point : aPoints )
    {
        if( aIsLeftToRight )
            point.x = -point.x;
        else
            point.y = -point.y;
    }

    return aPoints;
}


const int TOLERANCE = 20;

} // namespace


BOOST_AUTO_TEST_SUITE( SchArcShapes )


// A mirrored arc is drawn, plotted and saved as the mirror image of the arc, line endings included
BOOST_AUTO_TEST_CASE( MirroredArcKeepsItsEndings )
{
    const std::unique_ptr<SCH_SHAPE> arc = makeArc();
    const std::vector<VECTOR2I>      canvas = canvasEndings( *arc );
    const std::vector<VECTOR2I>      plotted = plotEndings( *arc );
    const std::vector<VECTOR2I>      saved = canvasEndings( *savedAndLoaded( *arc ) );

    BOOST_REQUIRE( !canvas.empty() );
    BOOST_REQUIRE( !plotted.empty() );

    for( bool isLeftToRight : { true, false } )
    {
        BOOST_TEST_CONTEXT( ( isLeftToRight ? "left to right" : "top to bottom" ) )
        {
            const std::unique_ptr<SCH_SHAPE> other = makeArc();

            if( isLeftToRight )
                other->MirrorHorizontally( 0 );
            else
                other->MirrorVertically( 0 );

            BOOST_CHECK( KI_TEST::samePoints( canvasEndings( *other ), mirrored( canvas, isLeftToRight ), TOLERANCE ) );
            BOOST_CHECK( KI_TEST::samePoints( plotEndings( *other ), mirrored( plotted, isLeftToRight ), TOLERANCE ) );
            BOOST_CHECK( KI_TEST::samePoints( canvasEndings( *savedAndLoaded( *other ) ),
                                              mirrored( saved, isLeftToRight ), TOLERANCE ) );
        }
    }
}


// A symbol is plotted through its transform without its items being mirrored first
BOOST_AUTO_TEST_CASE( ArcPlottedWithItsSymbolKeepsItsEndings )
{
    const std::unique_ptr<SCH_SHAPE> arc = makeArc();
    const std::vector<VECTOR2I>      upright = plotEndings( *arc );

    for( const TRANSFORM& transform :
         { TRANSFORM( 0, 1, -1, 0 ), TRANSFORM( -1, 0, 0, 1 ), TRANSFORM( 1, 0, 0, -1 ), TRANSFORM( 0, -1, -1, 0 ) } )
    {
        BOOST_TEST_CONTEXT( "transform " << transform.x1 << " " << transform.y1 << " " << transform.x2 << " "
                                         << transform.y2 )
        {
            std::vector<VECTOR2I> expected;

            for( const VECTOR2I& point : upright )
                expected.push_back( transform.TransformCoordinate( point ) );

            BOOST_CHECK( KI_TEST::samePoints( plotEndings( *arc, transform ), expected, TOLERANCE ) );
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

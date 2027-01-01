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

/**
 * A closed polygon is held as a closed outline with no repeated point, so whoever reads it point by point has to add the
 * closing edge itself.
 */

#include <boost/test/unit_test.hpp>

#include <gal/gal_display_options.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/shape_line_chain.h>
#include <plotters/plotters_pslike.h>
#include <richio.h>
#include <sch_item.h>
#include <sch_io/kicad_legacy/sch_io_kicad_legacy_lib_cache.h>
#include <sch_painter.h>
#include <sch_plotter.h>
#include <sch_render_settings.h>
#include <sch_shape.h>
#include <lib_symbol.h>


namespace
{

class POLYLINE_RECORDER : public SVG_PLOTTER
{
public:
    using SVG_PLOTTER::PlotPoly;

    void PlotPoly( const std::vector<VECTOR2I>& aCornerList, FILL_T, int, void* ) override
    {
        m_lines.push_back( aCornerList );
    }

    std::vector<std::vector<VECTOR2I>> m_lines;
};


SCH_SHAPE* makeTriangle()
{
    SCH_SHAPE* triangle = new SCH_SHAPE( SHAPE_T::POLY, LAYER_DEVICE );

    for( const VECTOR2I& point :
         { VECTOR2I( 0, 0 ), VECTOR2I( 25400, 0 ), VECTOR2I( 25400, 25400 ), VECTOR2I( 0, 0 ) } )
        triangle->AddPoint( point );

    triangle->NormalizeClosedPolygon();
    return triangle;
}

/// Every polygon and chain of lines the canvas is asked to draw
class POLYGON_RECORDER : public KIGFX::GAL
{
public:
    explicit POLYGON_RECORDER( KIGFX::GAL_DISPLAY_OPTIONS& aOptions ) :
            GAL( aOptions )
    {
    }

    void DrawPolygon( const std::deque<VECTOR2D>& aPoints ) override { record( aPoints.begin(), aPoints.end() ); }

    void DrawPolygon( const SHAPE_LINE_CHAIN& aChain ) override
    {
        record( aChain.CPoints().begin(), aChain.CPoints().end() );
    }

    void DrawPolyline( const std::deque<VECTOR2D>& aPoints ) override { record( aPoints.begin(), aPoints.end() ); }

    void DrawPolyline( const SHAPE_LINE_CHAIN& aChain ) override
    {
        record( aChain.CPoints().begin(), aChain.CPoints().end() );
    }

    std::vector<std::vector<VECTOR2D>> m_polygons;

private:
    template <typename ITERATOR>
    void record( ITERATOR aFirst, ITERATOR aLast )
    {
        std::vector<VECTOR2D>& points = m_polygons.emplace_back();

        for( ; aFirst != aLast; ++aFirst )
            points.emplace_back( aFirst->x, aFirst->y );
    }
};


/// A closed triangle that has arrows stored on it, as Shape Properties leaves one
SCH_SHAPE* makeTriangleWithArrows()
{
    SCH_SHAPE* triangle = makeTriangle();

    triangle->SetStartEndingStyle( LINE_ENDING_STYLE::ARROW );
    triangle->SetEndEndingStyle( LINE_ENDING_STYLE::CIRCLE );
    return triangle;
}


std::vector<std::vector<VECTOR2D>> paint( const SCH_SHAPE& aShape )
{
    KIGFX::GAL_DISPLAY_OPTIONS options;
    POLYGON_RECORDER           gal( options );
    KIGFX::SCH_PAINTER         painter( &gal );

    painter.Draw( &aShape, LAYER_DEVICE );
    return gal.m_polygons;
}


std::vector<std::vector<VECTOR2I>> plot( const SCH_SHAPE& aShape )
{
    SCH_RENDER_SETTINGS settings;
    POLYLINE_RECORDER   plotter;
    SCH_PLOT_OPTS       options;

    plotter.SetRenderSettings( &settings );
    const_cast<SCH_SHAPE&>( aShape ).Plot( &plotter, false, options, 0, 0, VECTOR2I( 0, 0 ), false );
    return plotter.m_lines;
}

} // namespace


BOOST_AUTO_TEST_SUITE( ClosedPolygonConsumers )


// #1158: a closed polygon has no ends, so its line endings are not drawn and its closing edge always is
BOOST_AUTO_TEST_CASE( CanvasAndPlotDrawAClosedPolygonWithoutItsEndings )
{
    std::unique_ptr<SCH_SHAPE> plain( makeTriangle() );
    std::unique_ptr<SCH_SHAPE> arrows( makeTriangleWithArrows() );

    const std::vector<std::vector<VECTOR2D>> painted = paint( *arrows );

    BOOST_REQUIRE_EQUAL( painted.size(), 1u );
    BOOST_REQUIRE_EQUAL( painted[0].size(), 4u );
    BOOST_CHECK( painted[0].front() == painted[0].back() );
    BOOST_CHECK( painted == paint( *plain ) );

    const std::vector<std::vector<VECTOR2I>> plotted = plot( *arrows );

    BOOST_REQUIRE_EQUAL( plotted.size(), 1u );
    BOOST_CHECK( plotted == plot( *plain ) );
}


// #1158: what is not drawn is not there to be clicked, measured or kept clear of either
BOOST_AUTO_TEST_CASE( AClosedPolygonsUndrawnEndingsTakeNoRoom )
{
    std::unique_ptr<SCH_SHAPE> plain( makeTriangle() );
    std::unique_ptr<SCH_SHAPE> arrows( makeTriangleWithArrows() );

    BOOST_CHECK( arrows->GetBoundingBox() == plain->GetBoundingBox() );

    // Just under the corner the circle was stored for, outside the triangle's outline
    BOOST_CHECK_EQUAL( arrows->HitTest( VECTOR2I( 25400, 27000 ), 0 ), plain->HitTest( VECTOR2I( 25400, 27000 ), 0 ) );

    // A clearance is kept from the outline alone
    SHAPE_POLY_SET plainCopper, arrowCopper;
    plain->TransformWithLineEndingsToPolygon( plainCopper, 1000, 100, ERROR_INSIDE );
    arrows->TransformWithLineEndingsToPolygon( arrowCopper, 1000, 100, ERROR_INSIDE );
    plainCopper.Simplify();
    arrowCopper.Simplify();
    BOOST_CHECK_GT( plainCopper.Area(), 0.0 );
    BOOST_CHECK_EQUAL( arrowCopper.Area(), plainCopper.Area() );
}


BOOST_AUTO_TEST_SUITE_END()

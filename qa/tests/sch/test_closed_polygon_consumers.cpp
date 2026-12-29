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

#include <plotters/plotters_pslike.h>
#include <richio.h>
#include <sch_item.h>
#include <sch_io/kicad_legacy/sch_io_kicad_legacy_lib_cache.h>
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

} // namespace


BOOST_AUTO_TEST_SUITE( ClosedPolygonConsumers )


BOOST_AUTO_TEST_CASE( PlotDrawsTheClosingEdge )
{
    std::unique_ptr<SCH_SHAPE> triangle( makeTriangle() );
    SCH_RENDER_SETTINGS        settings;
    POLYLINE_RECORDER          plotter;
    SCH_PLOT_OPTS              options;

    plotter.SetRenderSettings( &settings );
    triangle->Plot( &plotter, false, options, 0, 0, VECTOR2I( 0, 0 ), false );

    BOOST_REQUIRE_EQUAL( plotter.m_lines.size(), 1 );
    BOOST_REQUIRE_EQUAL( plotter.m_lines[0].size(), 4 );
    BOOST_CHECK( plotter.m_lines[0].front() == plotter.m_lines[0].back() );
}


BOOST_AUTO_TEST_CASE( LegacyLibraryWritesTheClosingEdge )
{
    LIB_SYMBOL symbol( wxS( "triangle" ) );
    symbol.AddDrawItem( makeTriangle() );

    STRING_FORMATTER formatter;
    SCH_IO_KICAD_LEGACY_LIB_CACHE::SaveSymbol( &symbol, formatter );

    BOOST_CHECK_MESSAGE( formatter.GetString().find( "\nP 4 " ) != std::string::npos, formatter.GetString() );
}


BOOST_AUTO_TEST_SUITE_END()

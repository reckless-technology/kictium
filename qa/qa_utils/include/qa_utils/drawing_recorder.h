/*
 * This file is part of Kictium, a fork of KiCad.
 *
 * Copyright (C) 2027 Jonny Reckless <jonny@recklesstechnology.com>
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */

#pragma once

// A canvas and a plotter which keep what they are asked to draw, to compare the marks of one shape with those of
// another

#include <gal/gal_display_options.h>
#include <gal/graphics_abstraction_layer.h>
#include <geometry/shape_line_chain.h>
#include <plotters/plotters_pslike.h>

#include <wx/filename.h>

#include <algorithm>
#include <deque>
#include <vector>


namespace KI_TEST
{

/// The polygons, chains of lines and single lines drawn on the canvas
class DRAWING_GAL : public KIGFX::GAL
{
public:
    explicit DRAWING_GAL( KIGFX::GAL_DISPLAY_OPTIONS& aOptions ) :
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

    void DrawLine( const VECTOR2D& aStart, const VECTOR2D& aEnd ) override
    {
        m_lines.emplace_back( VECTOR2I( aStart ), VECTOR2I( aEnd ) );
    }

    std::vector<std::vector<VECTOR2I>> m_polygons;
    std::vector<SEG>                   m_lines;

private:
    template <typename ITERATOR>
    void record( ITERATOR aFirst, ITERATOR aLast )
    {
        std::vector<VECTOR2I>& points = m_polygons.emplace_back();

        for( ; aFirst != aLast; ++aFirst )
            points.emplace_back( *aFirst );
    }
};


/// The polygons, chains of lines and arcs given to a plotter
class DRAWING_PLOTTER : public SVG_PLOTTER
{
public:
    // Whatever is not recorded is written away
    DRAWING_PLOTTER() { OpenFile( wxFileName::CreateTempFileName( wxS( "qa_plot" ) ) ); }

    using SVG_PLOTTER::PlotPoly;

    void PlotPoly( const std::vector<VECTOR2I>& aCornerList, FILL_T, int, void* ) override
    {
        m_polygons.push_back( aCornerList );
    }

    using SVG_PLOTTER::Arc;

    void Arc( const VECTOR2D& aStart, const VECTOR2D& aMid, const VECTOR2D& aEnd, FILL_T, int ) override
    {
        m_polygons.push_back( { VECTOR2I( aStart ), VECTOR2I( aMid ), VECTOR2I( aEnd ) } );
    }

    std::vector<std::vector<VECTOR2I>> m_polygons;
};


/// The corners of the outlines small enough to be a line ending, and the three points of each plotted arc, as against
/// the tessellated body of a curve
inline std::vector<VECTOR2I> endingCorners( const std::vector<std::vector<VECTOR2I>>& aPolygons )
{
    std::vector<VECTOR2I> corners;

    for( const std::vector<VECTOR2I>& polygon : aPolygons )
    {
        if( polygon.size() <= 6 )
            corners.insert( corners.end(), polygon.begin(), polygon.end() );
    }

    return corners;
}


/// Whether every point of each set is within the tolerance of a point of the other, in whatever order
inline bool samePoints( const std::vector<VECTOR2I>& aFirst, const std::vector<VECTOR2I>& aSecond, int aTolerance )
{
    auto covers = [aTolerance]( const std::vector<VECTOR2I>& aSet, const std::vector<VECTOR2I>& aPoints )
    {
        return std::all_of( aPoints.begin(), aPoints.end(),
                            [&]( const VECTOR2I& aPoint )
                            {
                                return std::any_of( aSet.begin(), aSet.end(),
                                                    [&]( const VECTOR2I& aOther )
                                                    {
                                                        return ( aOther - aPoint ).EuclideanNorm() <= aTolerance;
                                                    } );
                            } );
    };

    return covers( aFirst, aSecond ) && covers( aSecond, aFirst );
}

} // namespace KI_TEST

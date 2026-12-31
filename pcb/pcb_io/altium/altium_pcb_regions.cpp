/*
 * This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
 *
 * Copyright Reckless Technology.
 *
 * Portions derived from AltiumSharp, MIT License, Copyright (c) 2019-2026 Original Circuit Limited
 * (https://github.com/issus/AltiumSharp): the stream layout of a PCB library, the primitive record
 * layouts and the fixed tails of the pad and text records, re-implemented here from reading its
 * PcbLib writer.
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

#include "altium_pcb_regions.h"

#include "altium_pcb_writing.h"
#include "altium_pcb_primitive_writer.h"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include <geometry/shape_arc.h>
#include <geometry/shape_line_chain.h>
#include <trigo.h>
#include <math/vector2d.h>


// The file-scope private helpers below use the namespace's names
using namespace ALTIUM_PCB_WRITING;


namespace ALTIUM_PCB_WRITING
{

std::vector<OUTLINE_VERTEX> outlineVertices( const SHAPE_LINE_CHAIN& aChain )
{
    std::vector<OUTLINE_VERTEX> vertices;

    // Altium measures angles counter-clockwise on a page whose y axis points up
    auto angleOf = []( const VECTOR2I& aPoint, const VECTOR2I& aCenter )
    {
        double degrees = RAD2DEG( std::atan2( -static_cast<double>( aPoint.y - aCenter.y ),
                                              static_cast<double>( aPoint.x - aCenter.x ) ) );
        return degrees < 0 ? degrees + 360.0 : degrees;
    };

    auto isBetween = []( double aFrom, double aTo, double aAngle )
    {
        double span = std::fmod( aTo - aFrom + 720.0, 360.0 );
        double reach = std::fmod( aAngle - aFrom + 720.0, 360.0 );
        return reach <= span;
    };

    for( int i = 0; i < aChain.PointCount() && i != -1; i = aChain.NextShape( i ) )
    {
        OUTLINE_VERTEX vertex;

        if( aChain.IsArcStart( i ) )
        {
            const SHAPE_ARC& arc = aChain.Arc( aChain.ArcIndex( i ) );

            vertex.isRound = true;
            vertex.position = arc.GetP0();
            vertex.center = arc.GetCenter();
            vertex.radius = arc.GetRadius();

            double fromAngle = angleOf( arc.GetP0(), vertex.center );
            double toAngle = angleOf( arc.GetP1(), vertex.center );
            double midAngle = angleOf( arc.GetArcMid(), vertex.center );

            // A whole circle is two half circles: an arc from an angle to itself is none, to Altium
            if( ( arc.GetP0() - arc.GetP1() ).EuclideanNorm() < 10 )
            {
                vertex.startAngle = fromAngle;
                vertex.endAngle = std::fmod( fromAngle + 180.0, 360.0 );
                vertices.push_back( vertex );

                OUTLINE_VERTEX other = vertex;
                other.position = vertex.center * 2 - vertex.position;
                other.startAngle = vertex.endAngle;
                other.endAngle = vertex.startAngle;
                vertices.push_back( other );

                continue;
            }

            // The vertex is where the outline reaches the arc, and the arc runs counter-clockwise from its start
            // angle to its end angle
            if( isBetween( fromAngle, toAngle, midAngle ) )
            {
                vertex.startAngle = fromAngle;
                vertex.endAngle = toAngle;
            }
            else
            {
                vertex.startAngle = toAngle;
                vertex.endAngle = fromAngle;
            }
        }
        else
        {
            // The point after an arc is kept even where it is only the end of the arc: Altium draws an arc from its
            // vertex to the vertex after it, so an outline without that vertex draws the arc to wherever the next
            // line ends
            vertex.position = aChain.CPoint( i );
        }

        vertices.push_back( vertex );
    }

    return vertices;
}


std::vector<OUTLINE_VERTEX> closedOutlineVertices( const SHAPE_LINE_CHAIN& aChain )
{
    std::vector<OUTLINE_VERTEX> vertices = outlineVertices( aChain );

    // Unless the outline already ends on its first point
    if( !vertices.empty() && ( vertices.back().isRound || vertices.back().position != vertices.front().position ) )
    {
        OUTLINE_VERTEX closing;
        closing.position = vertices.front().position;
        vertices.push_back( closing );
    }

    return vertices;
}


} // namespace ALTIUM_PCB_WRITING


namespace
{

/// The vertices of a region's outline in the shape-based layout, which carries arcs
void appendRegionOutline( BYTES& aBody, const std::vector<OUTLINE_VERTEX>& aVertices )
{
    aBody.U32( static_cast<uint32_t>( aVertices.size() ) );

    // One more than the count: the closing vertex repeats the first, as a point
    for( size_t i = 0; i <= aVertices.size(); i++ )
    {
        const OUTLINE_VERTEX& vertex = aVertices[i % aVertices.size()];
        const bool            isClosing = i == aVertices.size();
        const bool            isRound = vertex.isRound && !isClosing;
        VECTOR2I              position = altiumPoint( vertex.position );
        VECTOR2I              center = altiumPoint( vertex.center );

        aBody.U8( isRound ? 1 : 0 ).I32( position.x ).I32( position.y );
        aBody.I32( isRound ? center.x : 0 ).I32( isRound ? center.y : 0 );
        aBody.I32( isRound ? toAltium( vertex.radius ) : 0 );
        aBody.F64( isRound ? vertex.startAngle : 0.0 ).F64( isRound ? vertex.endAngle : 0.0 );
    }
}


} // namespace


namespace ALTIUM_PCB_WRITING
{

void writeOutlineRegion( WRITER& aWriter, BYTES& aStream, int& aCount, const std::vector<OUTLINE_VERTEX>& aVertices,
                         int aLayer, bool aIsBoardCutout )
{
    BYTES body;
    commonHeader( body, aLayer, FLAGS_SAVED_UNLOCKED );
    body.U8( 0 );
    body.U16( 0 );
    body.U8( 0 ).U8( 0 );

    std::string properties = "V7_LAYER=" + altiumLayerName( aLayer )
                             + "|NAME= |KIND=0|SUBPOLYINDEX=65535|UNIONINDEX=0|ARCRESOLUTION=0.5mil"
                               "|ISSHAPEBASED=TRUE|CAVITYHEIGHT=0mil";

    if( aIsBoardCutout )
        properties += "|ISBOARDCUTOUT=TRUE";

    body.Raw( propertyBlock( properties ) );
    appendRegionOutline( body, aVertices );

    aStream.U8( RECORD_REGION ).Block( body.Data() );
    aCount++;
    (void) aWriter;
}


std::string vertexProperties( const std::vector<OUTLINE_VERTEX>& aVertices )
{
    std::string text;

    for( size_t i = 0; i < aVertices.size(); i++ )
    {
        const OUTLINE_VERTEX& vertex = aVertices[i];
        const std::string     index = std::to_string( i );
        const VECTOR2I        center = vertex.isRound ? vertex.center : VECTOR2I( 0, 0 );

        text += "|KIND" + index + "=" + ( vertex.isRound ? "1" : "0" );
        text += "|VX" + index + "=" + milText( shiftedX( vertex.position.x ) ) + "|VY" + index + "="
                + milText( -shiftedY( vertex.position.y ) );
        text += "|CX" + index + "=" + milText( shiftedX( center.x ) ) + "|CY" + index + "="
                + milText( -shiftedY( center.y ) );
        text += "|SA" + index + "=" + degreesText( vertex.startAngle ) + "|EA" + index + "="
                + degreesText( vertex.endAngle );
        text += "|R" + index + "=" + milText( vertex.radius );
    }

    return text;
}

} // namespace ALTIUM_PCB_WRITING

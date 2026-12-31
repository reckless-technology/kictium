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

#ifndef ALTIUM_PCB_REGIONS_H
#define ALTIUM_PCB_REGIONS_H

#include "altium_pcb_primitive_writer.h"

#include <string>
#include <vector>

#include <geometry/shape_line_chain.h>
#include <math/vector2d.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

/// One vertex of an outline, in KiCad's coordinates
struct OUTLINE_VERTEX
{
    bool     isRound = false;
    VECTOR2I position;
    VECTOR2I center;
    int      radius = 0;
    double   startAngle = 0.0;
    double   endAngle = 0.0;
};


/// The vertices of an outline as Altium holds them: a point, or an arc from where it starts as the outline goes
std::vector<OUTLINE_VERTEX> outlineVertices( const SHAPE_LINE_CHAIN& aChain );


/// The vertices of the outline of a polygon or of the board: Altium takes the last one as the closing one, so the
/// outline ends with a point where it began
std::vector<OUTLINE_VERTEX> closedOutlineVertices( const SHAPE_LINE_CHAIN& aChain );


/// A region of a board: an outline with arcs, as the shape-based stream holds it
void writeOutlineRegion( WRITER& aWriter, BYTES& aStream, int& aCount, const std::vector<OUTLINE_VERTEX>& aVertices,
                         int aLayer, bool aIsBoardCutout );


/// The properties that give a polygon or the board its outline: a vertex at a time, a point or an arc
std::string vertexProperties( const std::vector<OUTLINE_VERTEX>& aVertices );

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_REGIONS_H

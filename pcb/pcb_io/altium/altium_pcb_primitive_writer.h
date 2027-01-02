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

#ifndef ALTIUM_PCB_PRIMITIVE_WRITER_H
#define ALTIUM_PCB_PRIMITIVE_WRITER_H

#include "altium_pcb_writing.h"
#include "altium_pcb_layer_plan.h"
#include "altium_pcb_losses.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_shape.h>
#include <pcb_dimension.h>
#include <pcb_textbox.h>
#include <geometry/eda_angle.h>
#include <zone.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <layer_ids.h>
#include <math/vector2d.h>

#include <wx/string.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

/// Where a pad is in its footprint
VECTOR2I padPosition( const PAD& aPad );


/// What a pad has on one copper layer, in the terms Altium writes it
struct PAD_LAYER
{
    VECTOR2I size;
    VECTOR2I offset;
    int      shape = PAD_SHAPE_CIRCLE; ///< the base shape
    int      alternateShape = PAD_SHAPE_CIRCLE;
    int      cornerRadius = 0; ///< percent, 100 = round
};


class WRITER
{
public:
    WRITER( std::map<wxString, int>& aLosses, const LAYER_PLAN& aPlan ) :
            m_losses( aLosses ),
            m_plan( aPlan )
    {
    }

    /// The footprint's Data stream and how many primitives it holds
    std::vector<uint8_t> FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                        std::vector<wxString>& aWideStrings, std::vector<int>& aPadRecordIndices );

    /// The records of one kind a board holds, as the stream of that kind
    struct RECORD_STREAM
    {
        BYTES bytes;
        int   count = 0;
    };

    /**
     * Write a board's primitives rather than a footprint's: positions are the board's, every primitive says which net
     * and component it belongs to, and each kind of record has a stream of its own.
     *
     * @param aNetIndex maps a KiCad net code to the index of the net in the file's net table
     */
    void SetBoardMode( const std::map<int, int>& aNetIndex )
    {
        m_isBoard = true;
        m_netIndex = aNetIndex;
    }

    /// A footprint's content as a board holds it, owned by component \a aComponent
    void BoardFootprint( const FOOTPRINT& aFootprint, uint16_t aComponent );

    /// Who the next primitives belong to
    void SetOwner( uint16_t aNet, uint16_t aComponent, bool aIsLocked = false )
    {
        m_net = aNet;
        m_component = aComponent;
        m_isLocked = aIsLocked;
    }

    /// The polygon the next primitives are the poured copper of
    void SetPolygon( uint16_t aPolygon ) { m_polygon = aPolygon; }

    /**
     * Write the poured copper of a polygon: a region for each island, with the holes it has, on the polygon named by
     * SetPolygon(). A board keeps these in the stream Regions6, whose vertices are the plain kind, not the arcs of a
     * shape-based region.
     */
    void writePouredRegion( const SHAPE_POLY_SET& aFill, int aLayer )
    {
        m_isPour = true;
        writeRegion( aFill, aLayer );
        m_isPour = false;
    }

    uint16_t NetOf( int aNetCode ) const
    {
        auto found = m_netIndex.find( aNetCode );
        return found == m_netIndex.end() ? uint16_t( 0xFFFF ) : static_cast<uint16_t>( found->second );
    }

    std::map<int, RECORD_STREAM>& Streams() { return m_streams; }
    const std::vector<wxString>&  WideStrings() const { return m_wideStrings; }

    void writePad( const PAD& aPad );
    void writeVia( const PCB_VIA& aVia );
    void writeShape( const PCB_SHAPE& aShape );
    void writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator, bool aIsComment );
    void writeTextBox( const PCB_TEXTBOX& aTextBox, int aLayer );
    void writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer );
    void writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer );
    void writeRuleArea( const ZONE& aZone );
    void writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad = nullptr,
                      int aKeepoutRestrictions = -1, bool aIsBoardCutout = false, int aRegionKind = 0 );
    /// Whether a footprint's reference or value is written as a text record. A board keeps a hidden one, which its
    /// component says is hidden
    bool isFieldWritten( const PCB_FIELD& aField ) const;

    void loss( ALTIUM_PCB_LOSS aKind, int aCount = 1 ) { m_losses[AltiumPcbLossText( aKind )] += aCount; }

private:
    /// Where a text record stands, and how Altium is to place its text there
    struct TEXT_PLACE
    {
        VECTOR2I position;      ///< the lower left corner of the text or of its frame
        VECTOR2I location;      ///< the point of the frame the justification names
        double   rectWidth = 0; ///< the size of the frame, or of the box of a string
        int      rectHeight = 0;
        int      justification = 3; ///< ALTIUM_TEXT_POSITION
        double   rotationDegrees = 0;
        int      margin = 0; ///< a frame's margin
        bool     isFrame = false;
        bool     isJustified = false; ///< the reader is to use the justification
        bool     isInverted = false;  ///< a knockout
    };

    /// A text with its variables as Altium's special strings, and what Altium cannot fill in reported
    wxString specialStrings( const wxString& aText );

    void emitText( const EDA_TEXT& aText, wxString aString, int aLayer, const TEXT_PLACE& aPlace, int aHeight,
                   int aStrokeWidth, bool aIsDesignator, bool aIsComment );

    void writeFootprintContent( const FOOTPRINT& aFootprint );

    /// The header every primitive starts with, owned as the board says
    void header( BYTES& aBytes, int aLayer, uint16_t aFlags ) const
    {
        commonHeader( aBytes, aLayer, m_isLocked ? static_cast<uint16_t>( aFlags & ~0x0004 ) : aFlags, m_net,
                      m_component, m_polygon );
    }

    /// Where a pad is, in its footprint for a library and on the board for a board
    VECTOR2I positionOf( const PAD& aPad ) const { return m_isBoard ? aPad.GetPosition() : padPosition( aPad ); }

    EDA_ANGLE orientationOf( const PAD& aPad ) const
    {
        return m_isBoard ? aPad.GetOrientation() : aPad.GetFPRelativeOrientation();
    }

    /// Add a whole record to the stream of its kind
    void emitRecord( int aRecordType, const std::vector<uint8_t>& aBytes )
    {
        RECORD_STREAM& stream = m_isBoard ? m_streams[aRecordType] : m_libraryStream;
        stream.bytes.Raw( aBytes );
        stream.count++;
    }

    /// A pad of copper alone, of no size, that carries the number of another pad: what the reader makes of copper
    /// drawn over a pad
    bool isCopperExtension( const PAD& aPad ) const;

    /// Its copper as tracks, arcs and regions, which the reader folds back into a pad of that number
    void writeCopperExtension( const PAD& aPad );
    void writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth, int aLayer );
    void writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer );

    /// The vertex of \a aOutline the reader will pair \a aPad with: its nearest numbered pad inside the outline
    int startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const;

    const FOOTPRINT* m_footprint = nullptr;

    PAD_LAYER padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const;

    bool                         m_isBoard = false;
    RECORD_STREAM                m_libraryStream;
    std::map<int, RECORD_STREAM> m_streams;
    std::map<int, int>           m_netIndex;
    uint16_t                     m_net = 0xFFFF;
    uint16_t                     m_component = 0xFFFF;
    uint16_t                     m_polygon = 0xFFFF;
    bool                         m_isLocked = false;
    bool                         m_isPour = false;
    std::vector<wxString>        m_wideStrings;
    std::vector<int>             m_padRecordIndices;
    std::string                  m_footprintName;
    int                          m_padIndex = 0;
    std::map<wxString, int>&     m_losses;
    const LAYER_PLAN&            m_plan;
};


/// Whether a rule area is written as the board's Keep-Out layer: everything kept out of every copper layer
bool isKeepOutLayerArea( const ZONE& aZone );

/// Whether a rule area keeps the pour out and is written as a region on copper layers, which Altium's clearance rule
/// holds against the pour: neither the Keep-Out layer nor the polygon cutout of an area that keeps out the pour alone
bool isCopperRegionKeepingPourOut( const ZONE& aZone );


/**
 * Add the layers \a aFootprint draws on to \a aLayers: its graphical items (its own texts among them), and the layers
 * of its reference and value when \a aIsReferenceAndValueWritten. A board writes them as the component's designator
 * and comment; a library writes neither, so a layer only they are on would be an empty one (#969).
 */
void collectLayers( const FOOTPRINT& aFootprint, std::set<PCB_LAYER_ID>& aLayers, bool aIsReferenceAndValueWritten );


/**
 * A dimension as a record of Dimensions6: the aligned, radial and center kinds, which are the ones the reader maps.
 *
 * @return the record, or nothing when the dimension is of another kind
 */
std::vector<uint8_t> dimensionRecord( const PCB_DIMENSION_BASE& aDimension, int aAltiumLayer );

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_PRIMITIVE_WRITER_H

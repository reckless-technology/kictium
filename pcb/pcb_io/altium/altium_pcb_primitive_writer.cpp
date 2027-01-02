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

#include "altium_pcb_primitive_writer.h"
#include "altium_stroke_advances.h"

#include "altium_pcb_writing.h"
#include "altium_pcb_losses.h"
#include <io/altium/altium_parser_utils.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <board.h>
#include <convert_basic_shapes_to_polygon.h>
#include <footprint.h>
#include <lseq.h>
#include <pad.h>
#include <pcb_track.h>
#include <pcb_field.h>
#include <pcb_shape.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_dimension.h>
#include <geometry/eda_angle.h>
#include <gr_text.h>
#include <zone.h>
#include <geometry/shape_arc.h>
#include <geometry/shape_line_chain.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <string_utils.h>
#include <trigo.h>
#include <layer_ids.h>
#include <math/vector2d.h>

#include <wx/arrstr.h>
#include <wx/string.h>


// The file-scope private helpers below use the namespace's names
using namespace ALTIUM_PCB_WRITING;


namespace
{

/// The stroke width Altium is to hold. A bold stroke text's is its held width made bold, not clamped to the text's
/// size, so that the reader, which divides it out again, gets the held width back
int altiumStrokeWidth( const EDA_TEXT& aText )
{
    const int held = aText.GetTextThickness();

    if( held <= 0 )
        return aText.GetEffectiveTextPenWidth();

    const bool isStrokeFont = !aText.GetFont() || !aText.GetFont()->IsOutline();

    return aText.IsBold() && isStrokeFont ? KiROUND( held * BOLD_STROKE_MULTIPLIER ) : held;
}


/// A field of a binary record: where it starts, and how many bytes it takes
struct RECORD_FIELD
{
    size_t offset;
    size_t size;
};


/// Whether the fields are in order of offset, no two overlap, and each ends within a record of \a aLength bytes
template <size_t COUNT>
constexpr bool fieldsAreOrderedAndApart( const RECORD_FIELD ( &aFields )[COUNT], size_t aLength )
{
    for( size_t ii = 0; ii < COUNT; ++ii )
    {
        if( aFields[ii].offset + aFields[ii].size > aLength )
            return false;

        if( ii > 0 && aFields[ii - 1].offset + aFields[ii - 1].size > aFields[ii].offset )
            return false;
    }

    return true;
}


/**
 * A via's one subrecord, as AVIA6's constructor (altium_parser_pcb.cpp) reads it. Its first 31 bytes, the common
 * header, the position, the diameter, the hole and the layer span, are written in order; these are the fields after.
 */
struct VIA_SUBRECORD
{
    static constexpr size_t LENGTH = 213;

    static constexpr size_t THERMAL_RELIEF_AIR_GAP = 32;
    static constexpr size_t THERMAL_RELIEF_CONDUCTOR_COUNT = 36;
    static constexpr size_t THERMAL_RELIEF_CONDUCTOR_WIDTH = 38;
    static constexpr size_t FIRST_UNKNOWN_WIDTH = 42;  ///< the reader skips it; Altium writes 20 mil
    static constexpr size_t SECOND_UNKNOWN_WIDTH = 46; ///< the reader skips it; Altium writes 20 mil
    static constexpr size_t MODE = 74;                 ///< simple, top-middle-bottom or full stack
    static constexpr size_t DIAMETER_BY_LAYER = 75;    ///< 32 diameters, one per copper layer of Altium's
    static constexpr size_t LAYER_SLOTS = 32;

    static constexpr RECORD_FIELD FIELDS[] = {
        { THERMAL_RELIEF_AIR_GAP, 4 },         { THERMAL_RELIEF_CONDUCTOR_COUNT, 1 },
        { THERMAL_RELIEF_CONDUCTOR_WIDTH, 4 }, { FIRST_UNKNOWN_WIDTH, 4 },
        { SECOND_UNKNOWN_WIDTH, 4 },           { MODE, 1 },
        { DIAMETER_BY_LAYER, 4 * LAYER_SLOTS }
    };
};

static_assert( fieldsAreOrderedAndApart( VIA_SUBRECORD::FIELDS, VIA_SUBRECORD::LENGTH ) );


/**
 * A pad's fifth subrecord, as APAD6's constructor (altium_parser_pcb.cpp) reads it. Its first 61 bytes, the common
 * header, the position, the sizes, the hole, the shapes, the direction and whether it is plated, are written in order;
 * PAD_TAIL_TEMPLATE fills the rest, and these are the fields written over it.
 */
struct PAD_SUBRECORD_FIVE
{
    static constexpr size_t LENGTH = 202;
    static constexpr size_t TAIL_START = 61; ///< where PAD_TAIL_TEMPLATE starts

    static constexpr size_t MODE = 62; ///< simple, top-middle-bottom or full stack
    static constexpr size_t PASTE_MASK_EXPANSION = 86;
    static constexpr size_t SOLDER_MASK_EXPANSION = 90;
    static constexpr size_t PASTE_MASK_EXPANSION_MODE = 101; ///< by rule, or the manual expansion above
    static constexpr size_t SOLDER_MASK_EXPANSION_MODE = 102;
    static constexpr size_t HOLE_ROTATION = 106;
    static constexpr size_t LAYER_V7 = 114; ///< v7LayerId; the reader takes its first byte as the pad's to-layer
    static constexpr size_t IDENTITY = 126; ///< 32 bytes, fillIdentity's
    static constexpr size_t PAD_TO_DIE_LENGTH = 158;
    static constexpr size_t PAD_TO_DIE_DELAY = 194; ///< seconds, as a double

    static constexpr RECORD_FIELD FIELDS[] = { { MODE, 1 },
                                               { PASTE_MASK_EXPANSION, 4 },
                                               { SOLDER_MASK_EXPANSION, 4 },
                                               { PASTE_MASK_EXPANSION_MODE, 1 },
                                               { SOLDER_MASK_EXPANSION_MODE, 1 },
                                               { HOLE_ROTATION, 8 },
                                               { LAYER_V7, 4 },
                                               { IDENTITY, 32 },
                                               { PAD_TO_DIE_LENGTH, 4 },
                                               { PAD_TO_DIE_DELAY, 8 } };
};

static_assert( fieldsAreOrderedAndApart( PAD_SUBRECORD_FIVE::FIELDS, PAD_SUBRECORD_FIVE::LENGTH ) );
static_assert( PAD_SUBRECORD_FIVE::FIELDS[0].offset >= PAD_SUBRECORD_FIVE::TAIL_START );


/**
 * A text record's first subrecord, as ATEXT6's constructor (altium_parser_pcb.cpp) reads it. TEXT_TEMPLATE fills it;
 * the common header (its first 13 bytes) and these fields are written over the template.
 */
struct TEXT_SUBRECORD_ONE
{
    static constexpr size_t LENGTH = 252;

    static constexpr size_t POSITION_X = 13;
    static constexpr size_t POSITION_Y = 17;
    static constexpr size_t HEIGHT = 21;
    static constexpr size_t STROKE_FONT_TYPE = 25;
    static constexpr size_t ROTATION = 27; ///< degrees, as a double
    static constexpr size_t IS_MIRRORED = 35;
    static constexpr size_t STROKE_WIDTH = 36;
    static constexpr size_t IS_COMMENT = 40;
    static constexpr size_t IS_DESIGNATOR = 41;
    static constexpr size_t FONT_TYPE = 43;
    static constexpr size_t IS_BOLD = 44;
    static constexpr size_t IS_ITALIC = 45;
    static constexpr size_t FONT_NAME = 46; ///< 32 UTF-16 code units, ended by a zero
    static constexpr size_t FONT_NAME_LENGTH = 64;
    static constexpr size_t IS_INVERTED = 110;
    static constexpr size_t MARGIN_BORDER = 111; ///< a frame's margin, and a knockout's border
    static constexpr size_t WIDE_STRING_INDEX = 115;
    static constexpr size_t TEXTBOX_RECT_WIDTH = 124;
    static constexpr size_t TEXTBOX_RECT_HEIGHT = 128;
    static constexpr size_t TEXTBOX_RECT_JUSTIFICATION = 132;
    static constexpr size_t BARCODE_SECTION_FONT_TYPE = 160; ///< the font type the reader keeps when it reads this far
    static constexpr size_t LAYER_V7 = 226;                  ///< v7LayerId
    static constexpr size_t IS_FRAME = 230;
    static constexpr size_t IS_OFFSET_BORDER = 231;
    /// 1: Altium places the text from LOCATION and TEXTBOX_RECT_JUSTIFICATION, and works out POSITION from them when
    /// it opens the file; 0: it keeps POSITION and copies it to LOCATION. Altium writes 1 (#970).
    static constexpr size_t IS_JUSTIFICATION_VALID = 240;
    static constexpr size_t LOCATION_X = 244; ///< the point the text is justified about, as Altium's panel shows it
    static constexpr size_t LOCATION_Y = 248;

    static constexpr RECORD_FIELD FIELDS[] = { { POSITION_X, 4 },
                                               { POSITION_Y, 4 },
                                               { HEIGHT, 4 },
                                               { STROKE_FONT_TYPE, 2 },
                                               { ROTATION, 8 },
                                               { IS_MIRRORED, 1 },
                                               { STROKE_WIDTH, 4 },
                                               { IS_COMMENT, 1 },
                                               { IS_DESIGNATOR, 1 },
                                               { FONT_TYPE, 1 },
                                               { IS_BOLD, 1 },
                                               { IS_ITALIC, 1 },
                                               { FONT_NAME, FONT_NAME_LENGTH },
                                               { IS_INVERTED, 1 },
                                               { MARGIN_BORDER, 4 },
                                               { WIDE_STRING_INDEX, 4 },
                                               { TEXTBOX_RECT_WIDTH, 4 },
                                               { TEXTBOX_RECT_HEIGHT, 4 },
                                               { TEXTBOX_RECT_JUSTIFICATION, 1 },
                                               { BARCODE_SECTION_FONT_TYPE, 1 },
                                               { LAYER_V7, 4 },
                                               { IS_FRAME, 1 },
                                               { IS_OFFSET_BORDER, 1 },
                                               { IS_JUSTIFICATION_VALID, 1 },
                                               { LOCATION_X, 4 },
                                               { LOCATION_Y, 4 } };
};

static_assert( fieldsAreOrderedAndApart( TEXT_SUBRECORD_ONE::FIELDS, TEXT_SUBRECORD_ONE::LENGTH ) );


/**
 * The fixed part of a pad's fifth subrecord, from PAD_SUBRECORD_FIVE::TAIL_START on, as Altium writes a pad of a
 * library. It comes from AltiumSharp's PcbLib writer (see the license header), brought in with the PcbLib writer in
 * 06e3cb40cc (#273). PAD_SUBRECORD_FIVE's fields are written over it; the other bytes are written as they are here.
 */
const uint8_t PAD_TAIL_TEMPLATE[141] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x04, 0x00, 0xA0, 0x86, 0x01, 0x00, 0x40,
    0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F,
    0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x40, 0x9C, 0x00, 0x00, 0x00, 0x64, 0x9A, 0x92, 0x26, 0x10, 0xC7, 0xE4,
    0x41, 0xA3, 0x2B, 0x29, 0x17, 0xA5, 0x35, 0x2E, 0x67, 0x7F, 0xAB, 0x21, 0x20, 0xC3, 0x0B, 0x32, 0x47, 0xAD,
    0xCE, 0x6C, 0xB7, 0xB8, 0xC9, 0x7E, 0x68, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xFF,
    0x7F, 0x00, 0x01, 0x1A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

static_assert( PAD_SUBRECORD_FIVE::TAIL_START + sizeof( PAD_TAIL_TEMPLATE ) == PAD_SUBRECORD_FIVE::LENGTH );

/**
 * A text record's first subrecord as Altium writes a stroke font string. It comes from AltiumSharp's PcbLib writer
 * (see the license header), brought in with the PcbLib writer in 06e3cb40cc (#273). The common header and
 * TEXT_SUBRECORD_ONE's fields are written over it; the other bytes, the font names among them, are written as they are.
 *
 * Past the end of the two font names (bytes 56 to 109 and 172 to 224) Altium's own records hold bytes that differ
 * from one string to the next, in six strings Altium Designer 21.7.2 made: what was in its name buffers, not fields.
 * They are written as zeros here (#970).
 */
const uint8_t TEXT_TEMPLATE[252] = {
    0x21, 0x0C, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x50,
    0x8E, 0xF4, 0xFF, 0x80, 0x1A, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x46, 0x40, 0x00,
    0x40, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00,
    0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xCE, 0xE5,
    0x29, 0x00, 0x7F, 0x52, 0x07, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0xA0, 0x37, 0xA0, 0x00, 0x20, 0x0B, 0x20,
    0x00, 0x40, 0x0D, 0x03, 0x00, 0x40, 0x0D, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x41,
    0x00, 0x72, 0x00, 0x69, 0x00, 0x61, 0x00, 0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x06, 0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x50, 0x8E, 0xF4, 0xFF
};

static_assert( sizeof( TEXT_TEMPLATE ) == TEXT_SUBRECORD_ONE::LENGTH );


void putI32( std::vector<uint8_t>& aBytes, size_t aOffset, int32_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putU16( std::vector<uint8_t>& aBytes, size_t aOffset, uint16_t aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


void putF64( std::vector<uint8_t>& aBytes, size_t aOffset, double aValue )
{
    std::memcpy( aBytes.data() + aOffset, &aValue, sizeof( aValue ) );
}


} // namespace


namespace ALTIUM_PCB_WRITING
{

VECTOR2I padPosition( const PAD& aPad )
{
    const FOOTPRINT* parent = aPad.GetParentFootprint();

    if( !parent )
        return aPad.GetPosition();

    VECTOR2I relative = aPad.GetPosition() - parent->GetPosition();
    RotatePoint( relative, -parent->GetOrientation() );
    return relative;
}


} // namespace ALTIUM_PCB_WRITING


namespace
{

void writePoint( BYTES& aBytes, const VECTOR2I& aPoint )
{
    VECTOR2I point = altiumPoint( aPoint );
    aBytes.I32( point.x ).I32( point.y );
}


/// Whether a pad is custom of no anchor size, in copper alone, whatever pads it is beside
bool isCopperExtensionShape( const PAD& aPad )
{
    return aPad.GetAttribute() == PAD_ATTRIB::SMD && aPad.GetShape( PADSTACK::ALL_LAYERS ) == PAD_SHAPE::CUSTOM
           && aPad.GetSize( PADSTACK::ALL_LAYERS ).x <= 2 && aPad.GetSize( PADSTACK::ALL_LAYERS ).y <= 2
           && aPad.GetLayerSet().count() == 1;
}


} // namespace


namespace ALTIUM_PCB_WRITING
{

PAD_LAYER WRITER::padLayer( const PAD& aPad, PCB_LAYER_ID aLayer, bool& aIsOutline ) const
{
    PAD_LAYER result;
    result.size = aPad.GetSize( aLayer );
    result.offset = aPad.GetOffset( aLayer );

    switch( aPad.GetShape( aLayer ) )
    {
    case PAD_SHAPE::RECTANGLE:
        result.shape = PAD_SHAPE_RECT;
        result.alternateShape = PAD_SHAPE_RECT;
        break;

    case PAD_SHAPE::CIRCLE:
    case PAD_SHAPE::OVAL:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_CIRCLE;
        result.cornerRadius = 100;
        break;

    case PAD_SHAPE::ROUNDRECT:
        result.shape = PAD_SHAPE_CIRCLE;
        result.alternateShape = PAD_SHAPE_ROUND_RECT;
        result.cornerRadius =
                std::clamp( static_cast<int>( std::lround( aPad.GetRoundRectRadiusRatio( aLayer ) * 200.0 ) ), 0, 100 );
        break;

    case PAD_SHAPE::CHAMFERED_RECT:
        if( aPad.GetChamferPositions( aLayer ) == RECT_CHAMFER_ALL
            && std::abs( aPad.GetChamferRectRatio( aLayer ) - 0.25 ) < 1e-3 )
        {
            result.shape = PAD_SHAPE_OCTAGON;
            result.alternateShape = PAD_SHAPE_OCTAGON;
        }
        else
        {
            aIsOutline = true;
        }

        break;

    default: aIsOutline = true; break;
    }

    return result;
}


void WRITER::writeTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, int aWidth, int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aStart );
    writePoint( body, aEnd );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U16( 0 ); // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_TRACK, BYTES().U8( RECORD_TRACK ).Block( body.Data() ).Data() );
}


void WRITER::writeArc( const VECTOR2I& aCenter, int aRadius, double aStartAngle, double aEndAngle, int aWidth,
                       int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCenter );
    body.I32( toAltium( aRadius ) );
    body.F64( aStartAngle );
    body.F64( aEndAngle );
    body.I32( toAltium( aWidth ) );
    body.U16( 0 ); // sub-polygon
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_ARC, BYTES().U8( RECORD_ARC ).Block( body.Data() ).Data() );
}


void WRITER::writeArcShape( const SHAPE_ARC& aArc, int aWidth, int aLayer )
{
    VECTOR2I center = aArc.GetCenter();
    VECTOR2I start = aArc.GetP0();
    VECTOR2I end = aArc.GetP1();
    VECTOR2I mid = aArc.GetArcMid();

    // Altium measures angles counter-clockwise on a page whose y axis points up, and draws from the start angle to
    // the end angle that way
    auto angleOf = []( const VECTOR2I& aPoint, const VECTOR2I& aCenter )
    {
        double degrees = RAD2DEG( std::atan2( -static_cast<double>( aPoint.y - aCenter.y ),
                                              static_cast<double>( aPoint.x - aCenter.x ) ) );
        return degrees < 0 ? degrees + 360.0 : degrees;
    };

    double startAngle = angleOf( start, center );
    double endAngle = angleOf( end, center );
    double midAngle = angleOf( mid, center );

    // The mid point lies between the two ends on the way from the first to the second; if that way is
    // counter-clockwise the arc starts at the first end, otherwise at the second
    auto isBetween = []( double aFrom, double aTo, double aAngle )
    {
        double span = std::fmod( aTo - aFrom + 720.0, 360.0 );
        double reach = std::fmod( aAngle - aFrom + 720.0, 360.0 );
        return reach <= span;
    };

    if( !isBetween( startAngle, endAngle, midAngle ) )
        std::swap( startAngle, endAngle );

    writeArc( center, aArc.GetRadius(), startAngle, endAngle, aWidth, aLayer );
}


void WRITER::writeFill( const VECTOR2I& aCorner1, const VECTOR2I& aCorner2, int aLayer )
{
    BYTES body;
    header( body, aLayer, FLAGS_SAVED_UNLOCKED );
    writePoint( body, aCorner1 );
    writePoint( body, aCorner2 );
    body.F64( 0.0 );
    body.I32( 0 ); // solder mask expansion
    body.U8( 0 );  // paste mask expansion
    body.U32( v7LayerId( aLayer ) );
    body.U8( 0 ); // keepout restrictions
    body.Zeros( 3 );

    emitRecord( RECORD_FILL, BYTES().U8( RECORD_FILL ).Block( body.Data() ).Data() );
}


int WRITER::startVertex( const SHAPE_LINE_CHAIN& aOutline, const PAD& aPad ) const
{
    if( !m_footprint )
        return 0;

    // The reader gives a region to the numbered pad closest to the region's first vertex among those whose centre is
    // inside it, so the region starts at the vertex that makes this pad the one
    SHAPE_POLY_SET outlinePolygon;
    outlinePolygon.AddOutline( aOutline );

    std::vector<VECTOR2I> rivals;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && !other->GetNumber().IsEmpty() && outlinePolygon.Contains( other->GetPosition(), -1, 0 ) )
            rivals.push_back( other->GetPosition() );
    }

    auto distanceSquared = []( const VECTOR2I& aLeft, const VECTOR2I& aRight )
    {
        double dx = aLeft.x - aRight.x;
        double dy = aLeft.y - aRight.y;
        return dx * dx + dy * dy;
    };

    int    best = -1;
    double bestDistance = std::numeric_limits<double>::max();
    int    nearest = 0;
    double nearestDistance = std::numeric_limits<double>::max();

    for( int i = 0; i < aOutline.PointCount(); i++ )
    {
        double own = distanceSquared( aOutline.CPoint( i ), aPad.GetPosition() );
        bool   isOwn = true;

        for( const VECTOR2I& rival : rivals )
            isOwn = isOwn && own < distanceSquared( aOutline.CPoint( i ), rival );

        if( own < nearestDistance )
        {
            nearestDistance = own;
            nearest = i;
        }

        if( isOwn && own < bestDistance )
        {
            bestDistance = own;
            best = i;
        }
    }

    if( best < 0 )
    {
        const_cast<WRITER*>( this )->loss( ALTIUM_PCB_LOSS::CUSTOM_PAD_OUTLINE_WITHOUT_NEAREST_VERTEX );
        return nearest;
    }

    return best;
}


void WRITER::writeRegion( const SHAPE_POLY_SET& aPolygons, int aLayer, const PAD* aAnchorPad, int aKeepoutRestrictions,
                          bool aIsBoardCutout, int aRegionKind )
{
    for( int outlineIndex = 0; outlineIndex < aPolygons.OutlineCount(); outlineIndex++ )
    {
        const SHAPE_LINE_CHAIN& outline = aPolygons.COutline( outlineIndex );

        if( outline.PointCount() < 3 )
            continue;

        const int first = aAnchorPad ? startVertex( outline, *aAnchorPad ) : 0;

        BYTES body;
        header( body, aLayer, aKeepoutRestrictions >= 0 ? FLAGS_SAVED_UNLOCKED | FLAG_KEEPOUT : FLAGS_SAVED_UNLOCKED );
        body.U8( 0 );
        body.U16( static_cast<uint32_t>( aPolygons.HoleCount( outlineIndex ) ) );
        body.U8( 0 ).U8( 0 );

        std::string properties = "V7_LAYER=" + altiumLayerName( aLayer )
                                 + "|NAME= |KIND=" + std::to_string( aRegionKind )
                                 + "|SUBPOLYINDEX=65535|UNIONINDEX=0|ARCRESOLUTION=0.5mil|CAVITYHEIGHT=0mil";

        // A board keeps its regions in the stream of shape-based regions, whose outline vertices carry arcs
        properties += m_isBoard && !m_isPour ? "|ISSHAPEBASED=TRUE" : "|ISSHAPEBASED=FALSE";

        if( aIsBoardCutout )
            properties += "|ISBOARDCUTOUT=TRUE";

        if( aKeepoutRestrictions >= 0 )
            properties += "|KEEPOUTRESTRICTIONS=" + std::to_string( aKeepoutRestrictions );

        body.Raw( propertyBlock( properties ) );

        auto writeOutlineVertices = [&]( const SHAPE_LINE_CHAIN& aChain )
        {
            body.U32( static_cast<uint32_t>( aChain.PointCount() ) );

            // The count leaves out the closing vertex, which repeats the first
            for( int i = 0; i <= aChain.PointCount(); i++ )
            {
                VECTOR2I point = altiumPoint( aChain.CPoint( ( i + first ) % aChain.PointCount() ) );
                body.U8( 0 ).I32( point.x ).I32( point.y ).I32( 0 ).I32( 0 ).I32( 0 ).F64( 0.0 ).F64( 0.0 );
            }
        };

        auto writeVertices = [&]( const SHAPE_LINE_CHAIN& aChain )
        {
            body.U32( static_cast<uint32_t>( aChain.PointCount() ) );

            for( int i = 0; i < aChain.PointCount(); i++ )
            {
                VECTOR2I point = aChain.CPoint( ( i + ( &aChain == &outline ? first : 0 ) ) % aChain.PointCount() );
                body.F64( toAltiumDouble( shiftedX( point.x ) ) );
                body.F64( -toAltiumDouble( shiftedY( point.y ) ) );
            }
        };

        if( m_isBoard && !m_isPour )
            writeOutlineVertices( outline );
        else
            writeVertices( outline );

        for( int holeIndex = 0; holeIndex < aPolygons.HoleCount( outlineIndex ); holeIndex++ )
            writeVertices( aPolygons.CHole( outlineIndex, holeIndex ) );

        emitRecord( m_isPour ? RECORD_POURED_REGION : RECORD_REGION,
                    BYTES().U8( RECORD_REGION ).Block( body.Data() ).Data() );
    }
}


void WRITER::writeVia( const PCB_VIA& aVia )
{
    PCB_LAYER_ID top = F_Cu;
    PCB_LAYER_ID bottom = B_Cu;
    aVia.LayerPair( &top, &bottom );

    const int topAltium = m_plan.Altium( top );
    const int bottomAltium = m_plan.Altium( bottom );

    if( topAltium == 0 || bottomAltium == 0 )
    {
        loss( ALTIUM_PCB_LOSS::VIA_ON_UNMAPPED_LAYER );
        return;
    }

    if( aVia.GetViaType() == VIATYPE::MICROVIA )
        loss( ALTIUM_PCB_LOSS::MICROVIA_AS_BLIND_VIA );

    int mode = PAD_MODE_SIMPLE;

    if( aVia.Padstack().Mode() == PADSTACK::MODE::FRONT_INNER_BACK )
        mode = PAD_MODE_TOP_MIDDLE_BOTTOM;
    else if( aVia.Padstack().Mode() == PADSTACK::MODE::CUSTOM )
        mode = PAD_MODE_FULL_STACK;

    // The land on each slot of Altium's padstack: the top, the thirty mid layers, the bottom
    std::array<int, 32> lands;
    lands.fill( aVia.GetWidth( PADSTACK::ALL_LAYERS ) );

    if( mode == PAD_MODE_TOP_MIDDLE_BOTTOM )
    {
        lands.fill( aVia.GetWidth( PADSTACK::INNER_LAYERS ) );
        lands[0] = aVia.GetWidth( F_Cu );
        lands[31] = aVia.GetWidth( B_Cu );
    }
    else if( mode == PAD_MODE_FULL_STACK )
    {
        for( PCB_LAYER_ID layer : LSET::AllCuMask() )
        {
            const int altium = m_plan.Altium( layer );

            if( altium >= 1 && altium <= 32 )
                lands[altium - 1] = aVia.GetWidth( layer );
        }
    }

    uint16_t flags = FLAGS_SAVED_UNLOCKED;

    if( aVia.IsTented( F_Cu ) )
        flags |= FLAG_TENT_TOP;

    if( aVia.IsTented( B_Cu ) )
        flags |= FLAG_TENT_BOTTOM;

    std::vector<uint8_t> record( VIA_SUBRECORD::LENGTH, 0 );

    {
        BYTES head;
        header( head, ALTIUM_MULTI_LAYER, flags );
        writePoint( head, aVia.GetPosition() );
        head.I32( toAltium( lands[0] ) ).I32( toAltium( aVia.GetDrillValue() ) );
        head.U8( static_cast<uint32_t>( topAltium ) ).U8( static_cast<uint32_t>( bottomAltium ) );
        std::copy( head.Data().begin(), head.Data().end(), record.begin() );
    }

    // What Altium holds in the rest of a via the reader does not look at: the thermal relief to a plane
    putI32( record, VIA_SUBRECORD::THERMAL_RELIEF_AIR_GAP, toAltium( 254000 ) ); // 10 mil
    record[VIA_SUBRECORD::THERMAL_RELIEF_CONDUCTOR_COUNT] = 4;
    putI32( record, VIA_SUBRECORD::THERMAL_RELIEF_CONDUCTOR_WIDTH, toAltium( 254000 ) ); // 10 mil
    putI32( record, VIA_SUBRECORD::FIRST_UNKNOWN_WIDTH, toAltium( 508000 ) );
    putI32( record, VIA_SUBRECORD::SECOND_UNKNOWN_WIDTH, toAltium( 508000 ) );
    record[VIA_SUBRECORD::MODE] = static_cast<uint8_t>( mode );

    for( size_t slot = 0; slot < VIA_SUBRECORD::LAYER_SLOTS; slot++ )
        putI32( record, VIA_SUBRECORD::DIAMETER_BY_LAYER + 4 * slot, toAltium( lands[slot] ) );

    emitRecord( RECORD_VIA, BYTES().U8( RECORD_VIA ).Block( record ).Data() );
}


bool WRITER::isCopperExtension( const PAD& aPad ) const
{
    if( aPad.GetAttribute() != PAD_ATTRIB::SMD || aPad.GetShape( PADSTACK::ALL_LAYERS ) != PAD_SHAPE::CUSTOM
        || aPad.GetNumber().IsEmpty() || aPad.GetSize( PADSTACK::ALL_LAYERS ).x > 2
        || aPad.GetSize( PADSTACK::ALL_LAYERS ).y > 2 || ( aPad.GetLayerSet() & ~LSET::AllCuMask() ).any()
        || aPad.GetLayerSet().count() != 1 )
    {
        return false;
    }

    if( !m_footprint )
        return false;

    for( const PAD* other : m_footprint->Pads() )
    {
        if( other != &aPad && other->GetNumber() == aPad.GetNumber() && !isCopperExtensionShape( *other ) )
            return true;
    }

    return false;
}


void WRITER::writeCopperExtension( const PAD& aPad )
{
    const PCB_LAYER_ID layer = aPad.GetLayerSet().Seq().front();
    SHAPE_POLY_SET     filled;

    for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( PADSTACK::ALL_LAYERS ) )
    {
        std::unique_ptr<PCB_SHAPE> moved( static_cast<PCB_SHAPE*>( primitive->Clone() ) );
        moved->Rotate( VECTOR2I( 0, 0 ), orientationOf( aPad ) );
        moved->Move( positionOf( aPad ) );
        moved->SetLayer( layer );

        if( moved->IsAnyFill() || moved->GetShape() == SHAPE_T::POLY )
            moved->TransformShapeToPolygon( filled, layer, 0, 1000, ERROR_INSIDE );
        else
            writeShape( *moved );
    }

    filled.Simplify();
    writeRegion( filled, m_plan.Altium( layer ) );
}


} // namespace ALTIUM_PCB_WRITING


namespace
{

/// The restrictions of a rule area as Altium's keep-out restriction mask holds them: 1 vias, 2 tracks, 4 pours,
/// 0x18 pads
static int ruleAreaRestrictions( const ZONE& aZone )
{
    int restrictions = 0;

    if( aZone.GetDoNotAllowVias() )
        restrictions |= 0x01;

    if( aZone.GetDoNotAllowTracks() )
        restrictions |= 0x02;

    if( aZone.GetDoNotAllowZoneFills() )
        restrictions |= 0x04;

    if( aZone.GetDoNotAllowPads() )
        restrictions |= 0x18;

    return restrictions;
}


} // namespace


namespace ALTIUM_PCB_WRITING
{

bool isKeepOutLayerArea( const ZONE& aZone )
{
    const BOARD* board = aZone.GetBoard();
    const LSET   boardCopper = board ? LSET::AllCuMask( board->GetCopperLayerCount() ) : LSET::AllCuMask();

    return ruleAreaRestrictions( aZone ) == 0x1F && ( aZone.GetLayerSet() & boardCopper ) == boardCopper;
}


bool isCopperRegionKeepingPourOut( const ZONE& aZone )
{
    return aZone.GetDoNotAllowZoneFills() && ruleAreaRestrictions( aZone ) != 0x04 && !isKeepOutLayerArea( aZone );
}


void WRITER::writeRuleArea( const ZONE& aZone )
{
    const LSET copper = aZone.GetLayerSet() & LSET::AllCuMask();

    if( copper.none() )
    {
        loss( ALTIUM_PCB_LOSS::RULE_AREA_ON_NO_COPPER_LAYER );
        return;
    }

    // A footprint's rule area keeps its outline in the footprint's own frame, which is where a library holds it and
    // not where a board does. A ring (a keep-out drawn as an arc with a width) is held as one outline with a seam
    // that joins its two edges; Altium draws a hole in a region as an edge of its own and hit-tests the copper
    // between the edges, so the seam is taken out and the ring is written as an outline with a hole
    SHAPE_POLY_SET outline = m_isBoard ? aZone.GetBoardOutline() : *aZone.Outline();
    outline.Unfracture();

    const int restrictions = ruleAreaRestrictions( aZone );

    if( aZone.GetDoNotAllowFootprints() )
        loss( ALTIUM_PCB_LOSS::RULE_AREA_KEEPING_FOOTPRINTS_OUT );

    if( restrictions == 0 )
    {
        loss( ALTIUM_PCB_LOSS::RULE_AREA_WITHOUT_ALTIUM_RESTRICTION );
        return;
    }

    // A rule area that keeps everything out of every copper layer is what Altium's Keep-Out layer is: the layer
    // means "keep everything out", so the reader takes an empty restriction mask there for all of them. The same
    // area written as a region on each copper layer is an object of no net there, which Altium's clearance rule holds
    // against the tracks, pads and pours beside it (the copper keep-out of a part's body, a board edge keep-out),
    // though KiCad holds a rule area to no clearance at all
    if( isKeepOutLayerArea( aZone ) )
    {
        // Not flagged as a keep-out object: the keep-out tracks of a board made in Altium are plain primitives of that
        // layer, and Altium's checks hold those, but not a primitive with the keep-out flag, against the pads beside
        // them (a board edge keep-out against the shield pads of a jack: four Clearance violations in each original,
        // none in an export that wrote the flag). The reader takes the layer alone for "keep everything out"
        writeRegion( outline, ALTIUM_KEEP_OUT_LAYER, nullptr, -1 );
        return;
    }

    // A rule area that only keeps the pour out is what Altium calls a polygon cutout, a region of kind 1 that the
    // pours on its layer go around and that is no copper of its own: written as a keep-out region it is an object of
    // no net on a plane layer, which Altium's clearance rule holds against that layer's own pour
    if( restrictions == 0x04 )
    {
        for( PCB_LAYER_ID layer : copper )
            writeRegion( outline, m_plan.Altium( layer ), nullptr, -1, false, 1 );

        return;
    }

    // Every copper layer is the multi-layer, which is how the reader reads it back; any fewer is one region a layer
    if( copper == LSET::AllCuMask() )
    {
        writeRegion( outline, ALTIUM_MULTI_LAYER, nullptr, restrictions );
        return;
    }

    for( PCB_LAYER_ID layer : copper )
        writeRegion( outline, m_plan.Altium( layer ), nullptr, restrictions );
}


void WRITER::writePad( const PAD& aPad )
{
    const PADSTACK&  stack = aPad.Padstack();
    const PAD_ATTRIB attribute = aPad.GetAttribute();
    const bool       hasHole = aPad.HasHole();
    const int        padIndex = m_padIndex++;

    if( isCopperExtension( aPad ) )
    {
        writeCopperExtension( aPad );
        return;
    }

    const double direction = EDA_ANGLE( orientationOf( aPad ) ).Normalize().AsDegrees();

    int layer;

    if( hasHole || attribute == PAD_ATTRIB::PTH || attribute == PAD_ATTRIB::NPTH )
        layer = ALTIUM_MULTI_LAYER;
    else if( aPad.IsOnLayer( F_Cu ) && aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_MULTI_LAYER; // a pad with no hole on every copper layer is a multi-layer pad of no hole
    else if( aPad.IsOnLayer( F_Cu ) )
        layer = ALTIUM_TOP;
    else if( aPad.IsOnLayer( B_Cu ) )
        layer = ALTIUM_BOTTOM;
    else
    {
        loss( ALTIUM_PCB_LOSS::PAD_ON_NO_COPPER_LAYER );
        return;
    }

    const PCB_LAYER_ID referenceLayer = layer == ALTIUM_BOTTOM ? B_Cu : F_Cu;

    int mode = PAD_MODE_SIMPLE;

    if( stack.Mode() == PADSTACK::MODE::FRONT_INNER_BACK )
        mode = PAD_MODE_TOP_MIDDLE_BOTTOM;
    else if( stack.Mode() == PADSTACK::MODE::CUSTOM )
        mode = PAD_MODE_FULL_STACK;

    // The layer a slot of Altium's padstack stands for
    auto layerOfSlot = [&]( int aSlot ) -> PCB_LAYER_ID
    {
        if( aSlot == 0 )
            return F_Cu;

        if( aSlot == 31 )
            return B_Cu;

        return static_cast<PCB_LAYER_ID>( B_Cu + 2 * aSlot );
    };

    std::array<PAD_LAYER, 32> slots;
    bool                      isOutlinePad = false;

    for( int slot = 0; slot < 32; slot++ )
    {
        PCB_LAYER_ID source;

        if( mode == PAD_MODE_FULL_STACK )
            source = layerOfSlot( slot );
        else if( slot == 0 )
            source = F_Cu;
        else if( slot == 31 )
            source = B_Cu;
        else
            source = In1_Cu;

        bool isOutline = false;
        slots[slot] = padLayer( aPad, source, isOutline );

        // Only the layers the pad is drawn on count when deciding it is an outline
        if( isOutline && ( slot == 0 || slot == 31 ) )
            isOutlinePad = true;
        else if( isOutline )
            slots[slot].shape = slots[slot].alternateShape = PAD_SHAPE_RECT;
    }

    // A custom shape, a trapezoid or an odd chamfer is a numbered pad with a small anchor and a region that holds
    // the outline, which is how Altium holds a pad of any other shape
    SHAPE_POLY_SET                          outline;
    std::vector<std::unique_ptr<PCB_SHAPE>> strokes;
    VECTOR2I                                anchorSize = slots[layer == ALTIUM_BOTTOM ? 31 : 0].size;

    for( int slot : { 0, 31 } )
    {
        PCB_LAYER_ID outlineLayer = layerOfSlot( slot );

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
            isOutlinePad = true;
    }

    if( isOutlinePad )
    {
        const int          maxError = 1000;
        const PCB_LAYER_ID outlineLayer = referenceLayer;

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM )
        {
            // The primitives, turned and moved as the pad is
            for( const std::shared_ptr<PCB_SHAPE>& primitive : aPad.GetPrimitives( outlineLayer ) )
            {
                // A line is copper of its own on the pad, which the reader folds back into the pad it touches
                if( !primitive->IsAnyFill() && primitive->GetShape() != SHAPE_T::POLY )
                {
                    PCB_SHAPE* stroke = static_cast<PCB_SHAPE*>( primitive->Clone() );
                    stroke->Rotate( VECTOR2I( 0, 0 ), orientationOf( aPad ) );
                    stroke->Move( positionOf( aPad ) + aPad.GetOffset( outlineLayer ) );
                    stroke->SetLayer( outlineLayer );
                    strokes.emplace_back( stroke );
                    continue;
                }

                SHAPE_POLY_SET shapePolygon;
                primitive->TransformShapeToPolygon( shapePolygon, UNDEFINED_LAYER, 0, maxError, ERROR_INSIDE );
                shapePolygon.Rotate( orientationOf( aPad ) );
                shapePolygon.Move( positionOf( aPad ) + aPad.GetOffset( outlineLayer ) );
                outline.BooleanAdd( shapePolygon );
            }

            // the anchor stands in the place the pad is
            PAD_LAYER anchor;
            anchor.size = aPad.GetSize( outlineLayer );
            anchor.shape =
                    aPad.GetAnchorPadShape( outlineLayer ) == PAD_SHAPE::RECTANGLE ? PAD_SHAPE_RECT : PAD_SHAPE_CIRCLE;
            anchor.alternateShape = anchor.shape;
            anchor.cornerRadius = anchor.shape == PAD_SHAPE_CIRCLE ? 100 : 0;

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer = anchor;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }
        }
        else
        {
            aPad.TransformShapeToPolygon( outline, outlineLayer, 0, maxError, ERROR_INSIDE );

            int small = std::max( 1, std::min( anchorSize.x, anchorSize.y ) / 10 );

            for( PAD_LAYER& slotLayer : slots )
            {
                slotLayer.size = VECTOR2I( small, small );
                slotLayer.shape = slotLayer.alternateShape = PAD_SHAPE_CIRCLE;
                slotLayer.cornerRadius = 100;
                slotLayer.offset = VECTOR2I( 0, 0 );
            }

            loss( ALTIUM_PCB_LOSS::PAD_OUTLINE_AS_REGION );
        }

        outline.Simplify();

        if( aPad.GetShape( outlineLayer ) == PAD_SHAPE::CUSTOM && ( layer == ALTIUM_MULTI_LAYER ) )
            loss( ALTIUM_PCB_LOSS::THROUGH_HOLE_CUSTOM_PAD_ON_ONE_OUTER_LAYER );

        mode = PAD_MODE_SIMPLE;
    }

    // The hole
    int    hole = 0;
    int    holeShape = 0; // round
    int    slotLength = 0;
    double slotRotation = 0.0;

    if( hasHole )
    {
        VECTOR2I drill = aPad.GetDrillSize();

        switch( aPad.GetDrillShape() )
        {
        case PAD_DRILL_SHAPE::OBLONG:
            if( drill.x == drill.y )
            {
                hole = drill.x;
            }
            else
            {
                holeShape = 2;
                hole = std::min( drill.x, drill.y );
                slotLength = std::max( drill.x, drill.y );
                slotRotation = drill.x >= drill.y ? 0.0 : 90.0;
            }

            break;

        case PAD_DRILL_SHAPE::RECTANGLE:
            holeShape = 1;
            hole = std::max( drill.x, drill.y );

            if( drill.x != drill.y )
                loss( ALTIUM_PCB_LOSS::RECTANGULAR_HOLE_AS_SQUARE );

            break;

        default: hole = drill.x; break;
        }
    }

    uint16_t flags = FLAGS_SAVED_UNLOCKED;

    if( !aPad.IsOnLayer( F_Mask ) )
        flags |= FLAG_TENT_TOP;

    if( !aPad.IsOnLayer( B_Mask ) && layer != ALTIUM_TOP )
        flags |= FLAG_TENT_BOTTOM;

    // Subrecords one to four
    BYTES record;
    record.U8( RECORD_PAD );
    record.Raw( stringBlock( UnescapeString( aPad.GetNumber() ) ) );
    record.Raw( stringBlock( wxEmptyString ) );
    record.Raw( stringBlock( wxS( "|&|0" ) ) );
    record.Block( std::vector<uint8_t>( 1, 0 ) );

    // Subrecord five
    std::vector<uint8_t> five( PAD_SUBRECORD_FIVE::LENGTH, 0 );
    {
        BYTES head;
        header( head, layer, flags );
        writePoint( head, positionOf( aPad ) );

        VECTOR2I topSize = slots[0].size;
        VECTOR2I middleSize = slots[1].size;
        VECTOR2I bottomSize = slots[31].size;

        head.I32( toAltium( topSize.x ) ).I32( toAltium( topSize.y ) );
        head.I32( toAltium( middleSize.x ) ).I32( toAltium( middleSize.y ) );
        head.I32( toAltium( bottomSize.x ) ).I32( toAltium( bottomSize.y ) );
        head.I32( toAltium( hole ) );
        head.U8( slots[0].shape ).U8( slots[1].shape ).U8( slots[31].shape );
        head.F64( direction );
        head.U8( attribute == PAD_ATTRIB::NPTH ? 0 : 1 );

        std::copy( head.Data().begin(), head.Data().end(), five.begin() );
        std::copy( std::begin( PAD_TAIL_TEMPLATE ), std::end( PAD_TAIL_TEMPLATE ),
                   five.begin() + PAD_SUBRECORD_FIVE::TAIL_START );
    }

    five[PAD_SUBRECORD_FIVE::MODE] = static_cast<uint8_t>( mode );

    if( aPad.GetLocalSolderPasteMargin().has_value() )
    {
        putI32( five, PAD_SUBRECORD_FIVE::PASTE_MASK_EXPANSION, toAltium( *aPad.GetLocalSolderPasteMargin() ) );
        five[PAD_SUBRECORD_FIVE::PASTE_MASK_EXPANSION_MODE] = MODE_MANUAL;
    }
    else
    {
        five[PAD_SUBRECORD_FIVE::PASTE_MASK_EXPANSION_MODE] = MODE_RULE;
    }

    if( aPad.GetLocalSolderMaskMargin().has_value() )
    {
        putI32( five, PAD_SUBRECORD_FIVE::SOLDER_MASK_EXPANSION, toAltium( *aPad.GetLocalSolderMaskMargin() ) );
        five[PAD_SUBRECORD_FIVE::SOLDER_MASK_EXPANSION_MODE] = MODE_MANUAL;
    }
    else
    {
        five[PAD_SUBRECORD_FIVE::SOLDER_MASK_EXPANSION_MODE] = MODE_RULE;
    }

    putF64( five, PAD_SUBRECORD_FIVE::HOLE_ROTATION, holeShape == 2 ? slotRotation : 0.0 );
    putI32( five, PAD_SUBRECORD_FIVE::LAYER_V7, static_cast<int32_t>( v7LayerId( layer ) ) );

    std::string seed = m_footprintName + "/" + std::to_string( padIndex );
    fillIdentity( five.data() + PAD_SUBRECORD_FIVE::IDENTITY, 32, seed );

    putI32( five, PAD_SUBRECORD_FIVE::PAD_TO_DIE_LENGTH, toAltium( aPad.GetPadToDieLength() ) );

    if( aPad.GetPadToDieDelay() != 0 )
        putF64( five, PAD_SUBRECORD_FIVE::PAD_TO_DIE_DELAY, static_cast<double>( aPad.GetPadToDieDelay() ) / 1e18 );

    record.Block( five );

    // Subrecord six, the sizes and shapes of every layer and the shape of the hole
    BYTES six;

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.x ) );
    }

    for( int i = 0; i < 29; i++ )
    {
        VECTOR2I size = mode == PAD_MODE_FULL_STACK ? slots[i + 2].size : slots[1].size;
        six.I32( toAltium( size.y ) );
    }

    for( int i = 0; i < 29; i++ )
        six.U8( mode == PAD_MODE_FULL_STACK ? slots[i + 2].shape : slots[1].shape );

    six.U8( 0 );
    six.U8( holeShape );
    six.I32( toAltium( slotLength ) );
    six.F64( holeShape == 2 || holeShape == 1 ? slotRotation : 0.0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? toAltium( slots[slot].offset.x ) : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.I32( hasHole ? -toAltium( slots[slot].offset.y ) : 0 );

    bool hasRoundRect = false;

    for( const PAD_LAYER& slotLayer : slots )
        hasRoundRect |= slotLayer.alternateShape == PAD_SHAPE_ROUND_RECT;

    six.U8( hasRoundRect ? 1 : 0 );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].alternateShape
                                                                       : slots[1].alternateShape );

    for( int slot = 0; slot < 32; slot++ )
        six.U8( mode == PAD_MODE_FULL_STACK || slot == 0 || slot == 31 ? slots[slot].cornerRadius
                                                                       : slots[1].cornerRadius );

    record.Block( six.Data() );

    emitRecord( RECORD_PAD, record.Data() );

    if( isOutlinePad )
    {
        writeRegion( outline, layer == ALTIUM_BOTTOM ? ALTIUM_BOTTOM : ALTIUM_TOP, &aPad );

        for( const std::unique_ptr<PCB_SHAPE>& stroke : strokes )
            writeShape( *stroke );
    }
}


void WRITER::writeShape( const PCB_SHAPE& aShape )
{
    // A graphic on copper that KiCad holds on a net is copper of that net: the Fill or Region it becomes carries the
    // net, or Altium takes it for copper of no net and shorts it against every pad and via it covers
    struct NET_RESTORE
    {
        uint16_t& m_target;
        uint16_t  m_saved;
        ~NET_RESTORE() { m_target = m_saved; }
    } netRestore{ m_net, m_net };

    if( aShape.IsOnCopperLayer() && aShape.GetNetCode() > 0 )
        m_net = NetOf( aShape.GetNetCode() );

    int layer = m_plan.Altium( aShape.GetLayer() );

    if( layer == 0 )
    {
        loss( ALTIUM_PCB_LOSS::GRAPHIC_ON_UNMAPPED_LAYER );
        return;
    }

    const int width = aShape.GetWidth();
    const int maxError = 1000;

    if( aShape.GetStroke().GetLineStyle() != LINE_STYLE::SOLID
        && aShape.GetStroke().GetLineStyle() != LINE_STYLE::DEFAULT )
        loss( ALTIUM_PCB_LOSS::DASHED_LINE_AS_SOLID );

    switch( aShape.GetShape() )
    {
    case SHAPE_T::SEGMENT: writeTrack( aShape.GetStart(), aShape.GetEnd(), width, layer ); return;

    case SHAPE_T::ARC:
        writeArcShape( SHAPE_ARC( aShape.GetStart(), aShape.GetArcMid(), aShape.GetEnd(), 0 ), width, layer );
        return;

    case SHAPE_T::CIRCLE:
        if( !aShape.IsAnyFill() )
        {
            writeArc( aShape.GetCenter(), aShape.GetRadius(), 0.0, 360.0, width, layer );
            return;
        }

        break;

    case SHAPE_T::RECTANGLE:
        if( aShape.IsAnyFill() )
        {
            std::vector<VECTOR2I> corners = aShape.GetRectCorners();

            if( aShape.GetCornerRadius() == 0 && width == 0 && corners.size() == 4
                && ( ( corners[0].x == corners[1].x && corners[1].y == corners[2].y )
                     || ( corners[0].y == corners[1].y && corners[1].x == corners[2].x ) ) )
            {
                writeFill( corners[0], corners[2], layer );
                return;
            }
        }

        break;

    case SHAPE_T::POLY:
    case SHAPE_T::BEZIER: break;

    default: loss( ALTIUM_PCB_LOSS::GRAPHIC_SHAPE_UNSUPPORTED ); return;
    }

    // An outline of only two different points has no area: it is the line its stroke draws, whatever its fill
    // (#1183). As a region it would be nothing at all.
    if( aShape.GetShape() == SHAPE_T::POLY && aShape.GetPolyShape().OutlineCount() == 1 )
    {
        std::set<std::pair<int, int>> points;

        for( const VECTOR2I& point : aShape.GetPolyShape().COutline( 0 ).CPoints() )
            points.insert( { point.x, point.y } );

        if( points.size() == 2 )
        {
            writeTrack( VECTOR2I( points.begin()->first, points.begin()->second ),
                        VECTOR2I( points.rbegin()->first, points.rbegin()->second ), width, layer );
            return;
        }
    }

    if( aShape.IsAnyFill() )
    {
        SHAPE_POLY_SET polygons;
        aShape.TransformShapeToPolygon( polygons, aShape.GetLayer(), 0, maxError, ERROR_INSIDE );

        if( width > 0 && aShape.GetShape() != SHAPE_T::POLY )
            loss( ALTIUM_PCB_LOSS::FILLED_GRAPHIC_OUTLINE_MERGED, 0 );

        polygons.Simplify();
        writeRegion( polygons, layer );
        return;
    }

    // an outline: its edges as tracks and arcs
    for( SHAPE* effective : aShape.MakeEffectiveShapes( true ) )
    {
        if( effective->Type() == SH_SEGMENT )
        {
            SEG segment = static_cast<SHAPE_SEGMENT*>( effective )->GetSeg();
            writeTrack( segment.A, segment.B, width, layer );
        }
        else if( effective->Type() == SH_ARC )
        {
            writeArcShape( *static_cast<SHAPE_ARC*>( effective ), width, layer );
        }
        else if( effective->Type() == SH_LINE_CHAIN )
        {
            const SHAPE_LINE_CHAIN* chain = static_cast<SHAPE_LINE_CHAIN*>( effective );

            for( int i = 0; i < chain->SegmentCount(); i++ )
                writeTrack( chain->CSegment( i ).A, chain->CSegment( i ).B, width, layer );
        }
        else
        {
            loss( ALTIUM_PCB_LOSS::GRAPHIC_SHAPE_UNSUPPORTED );
        }

        delete effective;
    }
}


wxString WRITER::specialStrings( const wxString& aText )
{
    // A text already written as Altium writes a special string is one to Altium, whatever was meant
    if( AltiumPcbSpecialStringsToKiCadStrings( aText, {} ) != aText )
        loss( ALTIUM_PCB_LOSS::TEXT_TAKEN_AS_SPECIAL_STRING );

    std::set<wxString> needParameter;
    const wxString     text = AltiumPcbKiCadStringsToSpecialStrings( aText, &needParameter );

    if( !needParameter.empty() )
        loss( ALTIUM_PCB_LOSS::TEXT_VARIABLE_NEEDS_PARAMETER );

    if( text.Contains( wxS( "${" ) ) )
        loss( ALTIUM_PCB_LOSS::TEXT_VARIABLE_NOT_SUBSTITUTED );

    return text;
}


void WRITER::writeText( const BOARD_ITEM& aItem, const EDA_TEXT& aText, int aLayer, bool aIsDesignator,
                        bool aIsComment )
{
    wxString text = aText.GetText();

    // A library's designator and comment are the special strings; a board's hold the designator and comment themselves
    if( aIsDesignator && !m_isBoard )
        text = wxS( ".Designator" );
    else if( aIsComment && !m_isBoard )
        text = wxS( ".Comment" );
    else if( aIsDesignator || aIsComment )
        text = aText.GetText();
    else
        text = specialStrings( text );

    const bool     isMirrored = aText.IsMirrored();
    const VECTOR2I size = aText.GetTextSize();
    const int      height = std::max( size.y, 1 );
    // The angle KiCad draws the text at: a footprint's text that keeps upright is drawn turned half a turn, about its
    // anchor, where its stored angle would read upside down. Altium has no such property and draws the angle in the
    // record, so the record takes this angle and everything below is placed by it, mirrored or not (#943).
    const EDA_ANGLE angle = aText.GetDrawRotation();
    const bool      isMultiline = aText.GetText().Contains( wxS( "\n" ) );

    // A library's designator and comment are written to read the right way up in the footprint's own frame. On a board
    // they were turned to read well where the footprint stands, which in the frame of the footprint can be upside
    // down, and Altium draws such a text upside down, which reads as backwards. Altium places a string by the lower
    // left corner of its box, at the string's rotation: turned half a turn, the string takes the opposite corner of
    // the box for its anchor, and so covers the area it covered.
    const double angleDegrees = EDA_ANGLE( angle ).Normalize().AsDegrees();
    const bool   isTurned = !m_isBoard && ( aIsDesignator || aIsComment ) && !isMirrored && !isMultiline
                            && angleDegrees > 90.0 + 1e-6 && angleDegrees <= 270.0 + 1e-6;


    // KiCad draws the text on its own measure of the glyphs, which the reader copies; so the record is set to
    // land the reader's text where this text is
    std::unique_ptr<BOARD_ITEM> measuring( static_cast<BOARD_ITEM*>( aItem.Clone() ) );
    EDA_TEXT*                   measure = dynamic_cast<EDA_TEXT*>( measuring.get() );

    if( !measure )
        return;

    const int strokeWidth = altiumStrokeWidth( aText );

    const bool isTrueType = aText.GetFont() && aText.GetFont()->IsOutline();

    // What Altium is to call the text's height: the reader scales a TrueType one by its font
    int altiumHeight = height;

    if( isTrueType )
    {
        bool isAssumed = false;
        altiumHeight = KiROUND( height / AltiumTrueTypeSizeRatio( *aText.GetFont(), &isAssumed ) );

        if( isAssumed )
            loss( ALTIUM_PCB_LOSS::TRUETYPE_FONT_NOT_INSTALLED );

        if( size.x != size.y )
            loss( ALTIUM_PCB_LOSS::TRUETYPE_TEXT_EQUAL_WIDTH_AND_HEIGHT );
    }
    else
    {
        measure->SetFont( nullptr );
    }

    // A variable the board defines as nothing, as an import does Altium's .Legend, is measured by its name, which is
    // what the reader fits the width to
    if( measure->GetShownText( FOR_CANVAS ).IsEmpty() )
    {
        wxString literal = aText.GetText();
        literal.Replace( wxS( "${" ), wxS( "\\${" ) );
        measure->SetText( literal );
    }

    // Measured as the reader will hold it, which changes where a bold string's glyphs start
    measure->SetTextThickness( strokeWidth );
    measure->SetBoldFlag( aText.IsBold() );
    measure->MigrateLegacyBoldStrokeWidth();

    VECTOR2I position;
    VECTOR2I location;
    double   rectWidth = 0;
    int      rectHeight = height;

    TEXT_ATTRIBUTES original = measure->GetAttributes();
    // Left bottom (ALTIUM_TEXT_POSITION::LEFT_BOTTOM), what the position is the corner of; with byte 240 clear
    // neither Altium nor the reader reads it (#970). A frame's is its own.
    int justification = 3;

    // The reader falls back to justifying the text in a box when its glyph run has no width inside its pen
    bool isRun = !isMultiline && !isTrueType;

    if( isRun )
    {
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( false );
        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        measure->SetTextSize( VECTOR2I( height, height ) );

        if( measure->GetEffectiveTextShape()->BBox().GetWidth() - measure->GetEffectiveTextPenWidth() <= 0 )
            isRun = false;

        measure->SetAttributes( original );
    }

    if( isTrueType && !isMultiline )
    {
        // Where this text's ink is, against the ink of the left and bottom justified text the reader makes
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        const BOX2I originalInk = measure->GetEffectiveTextShape()->BBox();

        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        measure->SetTextSize( VECTOR2I( height, height ) );
        const BOX2I readerInk = measure->GetEffectiveTextShape()->BBox();
        measure->SetAttributes( original );

        // The reader puts the anchor below the position by its baseline offset (HelperSetTextAlignmentAndPos)
        VECTOR2I toPosition = originalInk.GetOrigin() - readerInk.GetOrigin() - VECTOR2I( 0, KiROUND( height * 0.17 ) );
        RotatePoint( toPosition, angle );

        position = aText.GetTextPos() + toPosition;
        rectWidth = originalInk.GetWidth();
    }
    else if( isRun )
    {
        // The reader measures a square left-bottom run and scales it
        measure->SetTextAngle( ANGLE_0 );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        measure->SetMirrored( isMirrored );

        // where this text's ink sits with the anchor at the origin
        measure->SetTextSize( size );
        BOX2I originalInk = measure->GetEffectiveTextShape()->BBox();

        measure->SetHorizJustify( GR_TEXT_H_ALIGN_LEFT );
        measure->SetVertJustify( GR_TEXT_V_ALIGN_BOTTOM );
        BOX2I leftBottomInk = measure->GetEffectiveTextShape()->BBox();

        VECTOR2I shift = originalInk.GetOrigin() - leftBottomInk.GetOrigin();

        VECTOR2I anchor = aText.GetTextPos() + [&]()
        {
            VECTOR2I rotated = shift;
            RotatePoint( rotated, angle );
            return rotated;
        }();

        // the reader's square run
        measure->SetMirrored( false );
        measure->SetTextSize( VECTOR2I( height, height ) );
        BOX2I  run = measure->GetEffectiveTextShape()->BBox();
        double pen = measure->GetEffectiveTextPenWidth();
        double centreWidth = run.GetWidth() - pen;

        double scale = std::clamp( static_cast<double>( size.x ) / height, 0.5, 1.35 );

        if( std::abs( scale - static_cast<double>( size.x ) / height ) > 1e-9 )
            loss( ALTIUM_PCB_LOSS::TEXT_WIDTH_FACTOR_OUT_OF_RANGE );

        if( centreWidth <= 0 )
            scale = 1.0;

        rectWidth = scale * centreWidth + 2.0 * strokeWidth;

        double sign = isMirrored ? -1.0 : 1.0;
        double alongRun = -( run.GetLeft() + pen / 2.0 ) * scale;
        double down = 0.1302 * height;

        VECTOR2I offset( KiROUND( sign * alongRun ), KiROUND( down ) );
        RotatePoint( offset, angle );
        position = anchor - offset;

        if( isTurned )
        {
            // from the lower left corner of the box to the upper right one, in the frame of the string; y is down
            VECTOR2I opposite( KiROUND( rectWidth ), -height );
            RotatePoint( opposite, angle );
            position += opposite;
        }

        measure->SetAttributes( original );
    }
    else
    {
        // A text of several lines is a text frame, as Altium makes of a string with a line break: Altium draws its
        // lines on rows only in a frame (byte 230), and aligns them in it by the justification (#1022). The frame is
        // as high as the box KiCad draws the lines in, at the square size the reader gives them, turned to no angle.
        measure->SetTextSize( VECTOR2I( height, height ) );
        measure->SetTextAngle( ANGLE_0 );
        measure->SetMirrored( false );
        measure->SetTextPos( VECTOR2I( 0, 0 ) );
        const BOX2I box = measure->GetTextBox( nullptr );
        measure->SetAttributes( original );

        rectHeight = std::max( static_cast<int>( box.GetHeight() ), 1 );

        // Altium wraps a line wider than its frame, so the frame is as wide as Altium draws the widest line in its
        // default stroke font, with a tenth to spare for the advances' error (a few percent); the justification's
        // point of the frame is its anchor, so a wider frame moves no line
        double widest = 0.0;

        for( const wxString& line : wxSplit( text, '\n', '\0' ) )
            widest = std::max( widest, AltiumStrokeRunWidth( line, ATEXT6::STROKE_FONT_TYPE::DEFAULT ) );

        rectWidth = isTrueType ? box.GetWidth() * 1.1 : ( widest * height + strokeWidth ) * 1.1;

        // A single line gets here when its glyphs are no wider than the pen (an "I"). No frame: the reader takes the
        // record's box less the stroke on both sides as its width, and the text height as its height
        double justifiedWidth = rectWidth;

        if( !isMultiline )
        {
            rectHeight = height;
            justifiedWidth -= 2.0 * strokeWidth;
        }

        // The point of the frame the justification names, as a fraction of its width and height from the lower left
        int    column = 0;
        double across = 0.0;

        switch( aText.GetHorizJustify() )
        {
        case GR_TEXT_H_ALIGN_CENTER:
            column = 1;
            across = 0.5;
            break;
        case GR_TEXT_H_ALIGN_RIGHT:
            column = 2;
            across = 1.0;
            break;
        default: break;
        }

        int    row = 2;
        double up = 0.0;

        switch( aText.GetVertJustify() )
        {
        case GR_TEXT_V_ALIGN_TOP:
            row = 0;
            up = 1.0;
            break;
        case GR_TEXT_V_ALIGN_CENTER:
            row = 1;
            up = 0.5;
            break;
        default: break;
        }

        // ALTIUM_TEXT_POSITION: left top 1 to right bottom 9, by column then row
        justification = 1 + 3 * column + row;

        // Altium places the frame's lower left (the position) so that this point of it is the location. The reader
        // puts the text's anchor there, and then moves it by KiCad's baseline offset of the text's vertical
        // justification (altium_pcb.cpp, HelperSetTextAlignmentAndPos), so the position is the anchor less both.
        const double  sign = isMirrored ? -1.0 : 1.0;
        const double  strokeBaselines[3] = { -0.0407, 0.0355, 0.1225 };
        const double  outlineBaselines[3] = { -0.016, 0.085, 0.17 };
        const double* baselines = isTrueType ? outlineBaselines : strokeBaselines;

        VECTOR2I toLocation( KiROUND( sign * across * justifiedWidth ), -KiROUND( up * rectHeight ) );
        VECTOR2I toAnchor = toLocation + VECTOR2I( 0, KiROUND( height * baselines[row] ) );
        RotatePoint( toLocation, angle );
        RotatePoint( toAnchor, angle );

        position = aText.GetTextPos() - toAnchor;
        location = position + toLocation;

        if( size.x != size.y )
            loss( ALTIUM_PCB_LOSS::MULTILINE_TEXT_EQUAL_WIDTH_AND_HEIGHT );
    }

    TEXT_PLACE place;
    place.position = position;
    place.location = location;
    place.rectWidth = rectWidth;
    place.rectHeight = rectHeight;
    place.justification = justification;
    place.rotationDegrees = EDA_ANGLE( isTurned && isRun ? angle + ANGLE_180 : angle ).Normalize().AsDegrees();
    place.isFrame = isMultiline;
    place.isJustified = isMultiline || ( !isRun && !isTrueType );

    if( aItem.IsKnockout() )
    {
        // Altium knocks out TrueType texts only
        if( isTrueType )
        {
            place.isInverted = true;
            place.margin = GetKnockoutTextMargin( size, strokeWidth );
        }
        else
        {
            loss( ALTIUM_PCB_LOSS::STROKE_TEXT_KNOCKOUT );
        }
    }

    emitText( aText, text, aLayer, place, altiumHeight, strokeWidth, aIsDesignator, aIsComment );
}


void WRITER::emitText( const EDA_TEXT& aText, wxString aString, int aLayer, const TEXT_PLACE& aPlace, int aHeight,
                       int aStrokeWidth, bool aIsDesignator, bool aIsComment )
{
    const bool isMirrored = aText.IsMirrored();

    // The record
    std::vector<uint8_t> record( std::begin( TEXT_TEMPLATE ), std::end( TEXT_TEMPLATE ) );

    {
        BYTES head;
        header( head, aLayer, FLAGS_SAVED_UNLOCKED );
        std::copy( head.Data().begin(), head.Data().end(), record.begin() );
    }

    VECTOR2I altium = altiumPoint( aPlace.position );
    putI32( record, TEXT_SUBRECORD_ONE::POSITION_X, altium.x );
    putI32( record, TEXT_SUBRECORD_ONE::POSITION_Y, altium.y );
    putI32( record, TEXT_SUBRECORD_ONE::HEIGHT, toAltium( aHeight ) );
    putU16( record, TEXT_SUBRECORD_ONE::STROKE_FONT_TYPE, 1 );
    putF64( record, TEXT_SUBRECORD_ONE::ROTATION, aPlace.rotationDegrees );
    record[TEXT_SUBRECORD_ONE::IS_MIRRORED] = isMirrored ? 1 : 0;
    putI32( record, TEXT_SUBRECORD_ONE::STROKE_WIDTH, toAltium( aStrokeWidth ) );
    putI32( record, TEXT_SUBRECORD_ONE::MARGIN_BORDER, toAltium( aPlace.margin ) );
    record[TEXT_SUBRECORD_ONE::IS_COMMENT] = aIsComment ? 1 : 0;
    record[TEXT_SUBRECORD_ONE::IS_DESIGNATOR] = aIsDesignator ? 1 : 0;
    const bool isTrueType = aText.GetFont() && aText.GetFont()->IsOutline();
    const auto fontType = static_cast<uint8_t>( isTrueType ? ALTIUM_TEXT_TYPE::TRUETYPE : ALTIUM_TEXT_TYPE::STROKE );

    record[TEXT_SUBRECORD_ONE::FONT_TYPE] = fontType;

    if( isTrueType )
    {
        const wxString name = aText.GetFont()->GetName();
        size_t         at = TEXT_SUBRECORD_ONE::FONT_NAME;

        std::fill_n( record.begin() + at, TEXT_SUBRECORD_ONE::FONT_NAME_LENGTH, 0 );

        // The last code unit stays zero
        for( size_t i = 0; i < name.length() && i < TEXT_SUBRECORD_ONE::FONT_NAME_LENGTH / 2 - 1; i++, at += 2 )
            putU16( record, at, static_cast<uint16_t>( name[i].GetValue() ) );
    }

    record[TEXT_SUBRECORD_ONE::IS_INVERTED] = aPlace.isInverted ? 1 : 0;
    record[TEXT_SUBRECORD_ONE::IS_BOLD] = aText.IsBold() ? 1 : 0;
    record[TEXT_SUBRECORD_ONE::IS_ITALIC] = aText.IsItalic() ? 1 : 0;
    putI32( record, TEXT_SUBRECORD_ONE::WIDE_STRING_INDEX, static_cast<int32_t>( m_wideStrings.size() ) );
    putI32( record, TEXT_SUBRECORD_ONE::TEXTBOX_RECT_WIDTH,
            toAltium( static_cast<int>( std::lround( aPlace.rectWidth ) ) ) );
    putI32( record, TEXT_SUBRECORD_ONE::TEXTBOX_RECT_HEIGHT, toAltium( aPlace.rectHeight ) );
    record[TEXT_SUBRECORD_ONE::TEXTBOX_RECT_JUSTIFICATION] = static_cast<uint8_t>( aPlace.justification );
    record[TEXT_SUBRECORD_ONE::BARCODE_SECTION_FONT_TYPE] = fontType;
    putI32( record, TEXT_SUBRECORD_ONE::LAYER_V7, static_cast<int32_t>( v7LayerId( aLayer ) ) );
    record[TEXT_SUBRECORD_ONE::IS_FRAME] = aPlace.isFrame ? 1 : 0;
    record[TEXT_SUBRECORD_ONE::IS_OFFSET_BORDER] = 0;

    // A string is placed by its position: with the flag clear Altium keeps it and copies it to the location, which is
    // what this writes, for the writer does not work out Altium's location of a string (#970). A frame's location is
    // a point of its own box, worked out above, and with the flag set Altium places the frame from it.
    VECTOR2I altiumLocation = aPlace.isFrame ? altiumPoint( aPlace.location ) : altium;
    record[TEXT_SUBRECORD_ONE::IS_JUSTIFICATION_VALID] = aPlace.isJustified ? 1 : 0;
    putI32( record, TEXT_SUBRECORD_ONE::LOCATION_X, altiumLocation.x );
    putI32( record, TEXT_SUBRECORD_ONE::LOCATION_Y, altiumLocation.y );

    // Altium breaks a line with a carriage return and a line feed, in the record's string and in its wide string
    // alike; the reader takes either
    if( aString.Contains( wxS( "\n" ) ) )
        aString.Replace( wxS( "\n" ), wxS( "\r\n" ) );

    m_wideStrings.push_back( aString );

    BYTES textRecord;
    textRecord.U8( RECORD_TEXT ).Block( record );
    textRecord.Raw( stringBlock( aString ) );
    emitRecord( RECORD_TEXT, textRecord.Data() );
}


void WRITER::writeTextBox( const PCB_TEXTBOX& aTextBox, int aLayer )
{
    const std::vector<VECTOR2I> corners = aTextBox.GetCorners();

    if( aTextBox.IsBorderEnabled() && aTextBox.GetBorderWidth() >= 0 )
    {
        for( size_t i = 0; i < corners.size(); i++ )
            writeTrack( corners[i], corners[( i + 1 ) % corners.size()], aTextBox.GetBorderWidth(), aLayer );

        loss( ALTIUM_PCB_LOSS::TEXTBOX_BORDER_AS_LINES );

        if( aTextBox.GetStroke().GetLineStyle() > LINE_STYLE::SOLID )
            loss( ALTIUM_PCB_LOSS::DASHED_LINE_AS_SOLID );
    }

    const wxString text = specialStrings( aTextBox.GetText() );

    if( text.IsEmpty() || corners.size() != 4 )
        return;

    if( aTextBox.IsKnockout() )
        loss( ALTIUM_PCB_LOSS::TEXTBOX_KNOCKOUT );

    const VECTOR2I size = aTextBox.GetTextSize();
    const int      height = std::max( size.y, 1 );

    if( size.x != size.y )
        loss( ALTIUM_PCB_LOSS::MULTILINE_TEXT_EQUAL_WIDTH_AND_HEIGHT );

    const EDA_ANGLE angle = aTextBox.GetDrawRotation();
    const double    width = ( corners[1] - corners[0] ).EuclideanNorm();
    const double    boxHeight = ( corners[3] - corners[0] ).EuclideanNorm();
    const double    sign = aTextBox.IsMirrored() ? -1.0 : 1.0;

    // The frame turns about its position, its lower left corner, and a mirrored one runs to the left of it
    VECTOR2I toTopLeft( aTextBox.IsMirrored() ? -KiROUND( width ) : 0, -KiROUND( boxHeight ) );
    RotatePoint( toTopLeft, angle );

    int    column = 0;
    int    row = 0;
    double across = 0.0;
    double up = 1.0;

    switch( aTextBox.GetHorizJustify() )
    {
    case GR_TEXT_H_ALIGN_CENTER:
        column = 1;
        across = 0.5;
        break;
    case GR_TEXT_H_ALIGN_RIGHT:
        column = 2;
        across = 1.0;
        break;
    default: break;
    }

    switch( aTextBox.GetVertJustify() )
    {
    case GR_TEXT_V_ALIGN_CENTER:
        row = 1;
        up = 0.5;
        break;
    case GR_TEXT_V_ALIGN_BOTTOM:
        row = 2;
        up = 0.0;
        break;
    default: break;
    }

    VECTOR2I toLocation( KiROUND( sign * across * width ), -KiROUND( up * boxHeight ) );
    RotatePoint( toLocation, angle );

    const int margins[4] = { aTextBox.GetMarginLeft(), aTextBox.GetMarginTop(), aTextBox.GetMarginRight(),
                             aTextBox.GetMarginBottom() };
    const auto [smallest, largest] = std::minmax_element( std::begin( margins ), std::end( margins ) );

    if( *smallest != *largest )
        loss( ALTIUM_PCB_LOSS::TEXTBOX_MARGINS_DIFFER );

    int altiumHeight = height;

    if( aTextBox.GetFont() && aTextBox.GetFont()->IsOutline() )
    {
        bool isAssumed = false;
        altiumHeight = KiROUND( height / AltiumTrueTypeSizeRatio( *aTextBox.GetFont(), &isAssumed ) );

        if( isAssumed )
            loss( ALTIUM_PCB_LOSS::TRUETYPE_FONT_NOT_INSTALLED );
    }

    TEXT_PLACE place;
    place.position = corners[0] - toTopLeft;
    place.location = place.position + toLocation;
    place.rectWidth = width;
    place.rectHeight = KiROUND( boxHeight );
    // ALTIUM_TEXT_POSITION: left top 1 to right bottom 9, by column then row
    place.justification = 1 + 3 * column + row;
    place.rotationDegrees = EDA_ANGLE( angle ).Normalize().AsDegrees();
    place.margin = *largest;
    place.isFrame = true;
    place.isJustified = true;

    const int strokeWidth = altiumStrokeWidth( aTextBox );

    emitText( aTextBox, text, aLayer, place, altiumHeight, strokeWidth, false, false );
}


std::vector<uint8_t> WRITER::FootprintData( const FOOTPRINT& aFootprint, int& aPrimitiveCount,
                                            std::vector<wxString>& aWideStrings, std::vector<int>& aPadRecordIndices )
{
    m_libraryStream = RECORD_STREAM();
    m_wideStrings.clear();
    m_padRecordIndices.clear();
    m_libraryStream.bytes.Raw( stringBlock( aFootprint.GetFPID().GetLibItemName().wx_str() ) );

    writeFootprintContent( aFootprint );

    aPrimitiveCount = m_libraryStream.count;
    aWideStrings = m_wideStrings;
    aPadRecordIndices = m_padRecordIndices;
    return m_libraryStream.bytes.Data();
}


void WRITER::BoardFootprint( const FOOTPRINT& aFootprint, uint16_t aComponent )
{
    m_component = aComponent;
    writeFootprintContent( aFootprint );
    m_component = 0xFFFF;
    m_net = 0xFFFF;
    m_footprint = nullptr;
}


bool WRITER::isFieldWritten( const PCB_FIELD& aField ) const
{
    return !aField.GetText().IsEmpty() && ( aField.IsVisible() || m_isBoard )
           && m_plan.Altium( aField.GetLayer() ) != 0;
}


void WRITER::writeFootprintContent( const FOOTPRINT& aFootprint )
{
    m_padIndex = 0;
    m_footprint = &aFootprint;
    m_footprintName = aFootprint.GetFPID().GetLibItemName().wx_str().ToStdString();

    if( m_isBoard )
        m_footprintName += "/" + aFootprint.GetReference().ToStdString();

    for( const PAD* pad : aFootprint.Pads() )
    {
        m_net = NetOf( pad->GetNetCode() );

        if( !m_isBoard )
            m_padRecordIndices.push_back( m_libraryStream.count );

        writePad( *pad );
    }

    m_net = 0xFFFF;

    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
    {
        if( item->Type() == PCB_SHAPE_T )
        {
            writeShape( *static_cast<const PCB_SHAPE*>( item ) );
        }
        else if( item->Type() == PCB_TEXT_T )
        {
            const PCB_TEXT* text = static_cast<const PCB_TEXT*>( item );
            int             layer = m_plan.Altium( text->GetLayer() );

            if( text->GetText().IsEmpty() )
                continue; // nothing to lose
            else if( !text->IsVisible() )
                loss( ALTIUM_PCB_LOSS::HIDDEN_TEXT );
            else if( layer == 0 )
                loss( ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER );
            else
                writeText( *text, *text, layer, false, false );
        }
        else if( item->Type() == PCB_TEXTBOX_T )
        {
            const PCB_TEXTBOX* box = static_cast<const PCB_TEXTBOX*>( item );
            const int          layer = m_plan.Altium( box->GetLayer() );

            if( layer == 0 )
                loss( ALTIUM_PCB_LOSS::TEXT_ON_UNMAPPED_LAYER );
            else
                writeTextBox( *box, layer );
        }
        else
        {
            loss( ALTIUM_PCB_LOSS::GRAPHIC_ITEM_UNSUPPORTED );
        }
    }

    for( const PCB_FIELD* field : { &aFootprint.Reference(), &aFootprint.Value() } )
    {
        if( isFieldWritten( *field ) )
        {
            writeText( *field, *field, m_plan.Altium( field->GetLayer() ), field == &aFootprint.Reference(),
                       field == &aFootprint.Value() );
        }
        else if( !field->GetText().IsEmpty() )
        {
            loss( ALTIUM_PCB_LOSS::HIDDEN_REFERENCE_OR_VALUE );
        }
    }

    for( const ZONE* zone : aFootprint.Zones() )
    {
        if( zone->GetIsRuleArea() )
            writeRuleArea( *zone );
        else
            loss( ALTIUM_PCB_LOSS::FOOTPRINT_ZONE );
    }
}


void collectLayers( const FOOTPRINT& aFootprint, std::set<PCB_LAYER_ID>& aLayers, bool aIsReferenceAndValueWritten )
{
    for( const BOARD_ITEM* item : aFootprint.GraphicalItems() )
        aLayers.insert( item->GetLayer() );

    if( aIsReferenceAndValueWritten )
    {
        aLayers.insert( aFootprint.Reference().GetLayer() );
        aLayers.insert( aFootprint.Value().GetLayer() );
    }
}


std::vector<uint8_t> dimensionRecord( const PCB_DIMENSION_BASE& aDimension, int aAltiumLayer )
{
    std::string kind;
    VECTOR2I    arrow = aDimension.GetStart(); // where the reader finds the dimension line
    double      height = 0.0;
    double      angle = 0.0;
    int         referenceCount = 2;

    switch( aDimension.Type() )
    {
    case PCB_DIM_ALIGNED_T:
    {
        kind = "1";

        // The reader puts the crossbar where the line from the first reference to the arrow says, and takes its
        // distance as the height with a sign for the side
        const VECTOR2I start = aDimension.GetStart();
        const VECTOR2I span = aDimension.GetEnd() - start;
        const int      dimensionHeight = static_cast<const PCB_DIM_ALIGNED&>( aDimension ).GetHeight();

        if( dimensionHeight != 0 && span != VECTOR2I( 0, 0 ) )
        {
            VECTOR2I direction = span.Perpendicular().Resize( std::abs( dimensionHeight ) );

            if( ( dimensionHeight > 0 ) != ( direction.Cross( span ) <= 0 ) )
                direction = -direction;

            arrow = start + direction;
        }

        break;
    }

    case PCB_DIM_RADIAL_T:
        kind = "3";
        arrow = aDimension.GetEnd();
        break;

    case PCB_DIM_CENTER_T:
    {
        kind = "7";
        referenceCount = 0;
        arrow = aDimension.GetStart();

        const VECTOR2I target = aDimension.GetEnd() - aDimension.GetStart();
        height = 2.0 * target.EuclideanNorm();

        // The reader turns a vector along the y axis by the angle to find the other end
        if( height > 0 )
        {
            const VECTOR2I along( 0, KiROUND( height / 2.0 ) );
            double         best = 0.0;
            double         bestError = std::numeric_limits<double>::max();

            for( double candidate :
                 { EDA_ANGLE( VECTOR2D( target ) ).AsDegrees() - EDA_ANGLE( VECTOR2D( along ) ).AsDegrees(),
                   EDA_ANGLE( VECTOR2D( along ) ).AsDegrees() - EDA_ANGLE( VECTOR2D( target ) ).AsDegrees() } )
            {
                VECTOR2I turned = along;
                RotatePoint( turned, EDA_ANGLE( candidate, DEGREES_T ) );
                const double error = ( turned - target ).EuclideanNorm();

                if( error < bestError )
                {
                    bestError = error;
                    best = candidate;
                }
            }

            angle = best;
        }

        break;
    }

    default: return {};
    }

    const std::string layer = altiumLayerName( aAltiumLayer );

    std::string properties = "|SELECTION=FALSE|LAYER=" + layer + "|LAYER_V7=" + layer
                             + "|LOCKED=FALSE|POLYGONOUTLINE=FALSE|USERROUTED=TRUE|KEEPOUT=FALSE|UNIONINDEX=0"
                               "|DIMENSIONLAYER="
                             + layer + "|DIMENSIONLOCKED=FALSE|DIMENSIONKIND=" + kind;

    const VECTOR2I text = aDimension.GetTextPos();
    const VECTOR2I secondArrow = arrow + ( aDimension.GetEnd() - aDimension.GetStart() );

    // The bounds of what the dimension draws, as Altium keeps them
    BOX2I bounds( aDimension.GetStart() );
    bounds.Merge( aDimension.GetEnd() );
    bounds.Merge( arrow );
    bounds.Merge( secondArrow );
    bounds.Merge( text );

    properties += "|PRIMITIVELOCK=FALSE|OBJECTID=13|DRCERROR=FALSE|VINDEXFORSAVE=0";
    properties += "|LX=" + milText( shiftedX( bounds.GetLeft() ) ) + "|LY=" + milText( -shiftedY( bounds.GetBottom() ) )
                  + "|HX=" + milText( shiftedX( bounds.GetRight() ) )
                  + "|HY=" + milText( -shiftedY( bounds.GetTop() ) );
    properties += "|X1=" + milText( shiftedX( arrow.x ) ) + "|Y1=" + milText( -shiftedY( arrow.y ) );
    properties += "|X2=" + milText( shiftedX( secondArrow.x ) ) + "|Y2=" + milText( -shiftedY( secondArrow.y ) );
    properties += "|TEXTX=" + milText( shiftedX( text.x ) ) + "|TEXTY=" + milText( -shiftedY( text.y ) );
    properties += "|HEIGHT=" + milText( KiROUND( height ) ) + "|ANGLE=" + degreesText( angle );
    properties += "|LINEWIDTH=" + milText( aDimension.GetLineThickness() );
    properties += "|TEXTHEIGHT=" + milText( aDimension.GetTextSize().y );
    properties += "|TEXTWIDTH=" + milText( aDimension.GetTextSize().x );
    properties += "|FONT=SANSSERIF|STYLE=None";
    properties += "|TEXTLINEWIDTH=" + milText( aDimension.GetTextThickness() );
    properties += "|TEXTPOSITION=Auto|TEXTFORMAT=10";
    properties += "|TEXTPRECISION=" + std::to_string( static_cast<int>( aDimension.GetPrecision() ) );
    properties += aDimension.IsItalic() ? "|ITALIC=TRUE" : "|ITALIC=FALSE";
    properties += "|BOLD=FALSE|USETTFONTS=FALSE|FONTNAME=Arial|TEXTGAP=" + milText( 0 )
                  + "|ARROWSIZE=" + milText( aDimension.GetArrowLength() ) + "|ARROWLINEWIDTH="
                  + milText( aDimension.GetLineThickness() ) + "|ARROWLENGTH=" + milText( aDimension.GetArrowLength() )
                  + "|ARROWPOSITION=Inside|EXTENSIONOFFSET=" + milText( aDimension.GetExtensionOffset() )
                  + "|EXTENSIONLINEWIDTH=" + milText( aDimension.GetLineThickness() )
                  + "|EXTENSIONPICKGAP=" + milText( aDimension.GetExtensionOffset() );

    const char* unitName = "Millimeters";
    const char* unitSuffix = "mm";

    switch( aDimension.GetUnits() )
    {
    case EDA_UNITS::INCH:
        unitName = "Inches";
        unitSuffix = "in";
        break;

    case EDA_UNITS::MILS:
        unitName = "Mils";
        unitSuffix = "mils";
        break;

    default: break;
    }

    properties += std::string( "|TEXTDIMENSIONUNIT=" ) + unitName;
    properties += textProperty( "TEXTPREFIX", aDimension.GetPrefix() );

    if( aDimension.GetUnitsFormat() == DIM_UNITS_FORMAT::NO_SUFFIX )
        properties += textProperty( "TEXTSUFFIX", aDimension.GetSuffix() );
    else
        properties += std::string( "|TEXTSUFFIX=" ) + unitSuffix;

    // Every reference is a point with no object behind it, as the ones of a dimension of a board made in Altium
    // are: -1 for the primitive, the object and the anchor, and the string Altium writes for none
    properties += "|REFERENCES_COUNT=" + std::to_string( referenceCount );

    if( referenceCount == 2 )
    {
        const VECTOR2I points[2] = { aDimension.GetStart(), aDimension.GetEnd() };

        for( int i = 0; i < 2; i++ )
        {
            const std::string prefix = "|REFERENCE" + std::to_string( i );
            properties += prefix + "PRIM=-1" + prefix + "OBJECTID=-1" + prefix + "OBJECTSTRING=NoObject" + prefix
                          + "POINTX=" + milText( shiftedX( points[i].x ) ) + prefix
                          + "POINTY=" + milText( -shiftedY( points[i].y ) ) + prefix + "ANCHOR=-1";
        }
    }

    properties += "|TEXT1X=" + milText( shiftedX( text.x ) ) + "|TEXT1Y=" + milText( -shiftedY( text.y ) )
                  + "|TEXT1ANGLE=" + degreesText( aDimension.GetTextAngleDegrees() ) + "|TEXT1MIRROR=FALSE";

    // The first byte of a record is the kind of dimension, by which Altium makes the object to read it into: a zero
    // there made it read into no object, and ADVPCB.DLL faulted on loading the section
    return BYTES().U8( static_cast<uint8_t>( std::stoi( kind ) ) ).U8( 0 ).Raw( propertyBlock( properties ) ).Data();
}

} // namespace ALTIUM_PCB_WRITING

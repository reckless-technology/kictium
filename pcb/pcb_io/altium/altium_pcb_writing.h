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

#ifndef ALTIUM_PCB_WRITING_H
#define ALTIUM_PCB_WRITING_H

#include "altium_parser_pcb.h"

#include <cstdint>
#include <string>

#include <io/altium/altium_writer_primitives.h>
#include <math/vector2d.h>

#include <wx/string.h>

/// The parts of the Altium PCB writers (altium_pcblib_writer.cpp, altium_pcbdoc_writer.cpp) that more
/// than one of their files uses (#867); internal to them.
namespace ALTIUM_PCB_WRITING
{

using ALTIUM_WRITING::BYTES;
using ALTIUM_WRITING::isLatin1;
using ALTIUM_WRITING::propertyBlock;
using ALTIUM_WRITING::stringBlock;
using ALTIUM_WRITING::toShortLatin1;
using ALTIUM_WRITING::zlibCompress;

/// The value of one of the importer's ids (altium_parser_pcb.h), as the writer puts it in a record: the writer and the
/// reader take each id from the one enum, so that they cannot disagree (#840)
template <typename ENUM>
constexpr int altiumId( ENUM aId )
{
    return static_cast<int>( aId );
}

constexpr int RECORD_ARC = altiumId( ALTIUM_RECORD::ARC );
constexpr int RECORD_PAD = altiumId( ALTIUM_RECORD::PAD );
constexpr int RECORD_VIA = altiumId( ALTIUM_RECORD::VIA );
constexpr int RECORD_TRACK = altiumId( ALTIUM_RECORD::TRACK );
constexpr int RECORD_TEXT = altiumId( ALTIUM_RECORD::TEXT );
constexpr int RECORD_FILL = altiumId( ALTIUM_RECORD::FILL );
constexpr int RECORD_REGION = altiumId( ALTIUM_RECORD::REGION );

/// Not a record of the file: the poured copper of a polygon, which a board keeps in the stream Regions6
constexpr int RECORD_POURED_REGION = 0x100 + RECORD_REGION;

/// How far the poured copper is drawn back from KiCad's fill, in nanometers: twice the worst shortfall measured against
/// the rules of the boards this was compared with (0.104 micron)
constexpr int POUR_RETREAT = 200;

/// The most a rounded corner of a keep-out's clearance band may fall short of its circle, in nanometers: the band is
/// grown by it as well, so that a chord of the corner never comes nearer the keep-out than the rule
constexpr int KEEP_OUT_ARC_ERROR = 500;

constexpr int ALTIUM_TOP = altiumId( ALTIUM_LAYER::TOP_LAYER );
constexpr int ALTIUM_BOTTOM = altiumId( ALTIUM_LAYER::BOTTOM_LAYER );
constexpr int ALTIUM_MULTI_LAYER = altiumId( ALTIUM_LAYER::MULTI_LAYER );
constexpr int ALTIUM_KEEP_OUT_LAYER = altiumId( ALTIUM_LAYER::KEEP_OUT_LAYER );
constexpr int ALTIUM_FIRST_MECHANICAL = altiumId( ALTIUM_LAYER::MECHANICAL_1 );
constexpr int MECHANICAL_SLOTS = 16;

constexpr int PAD_SHAPE_CIRCLE = altiumId( ALTIUM_PAD_SHAPE::CIRCLE );
constexpr int PAD_SHAPE_RECT = altiumId( ALTIUM_PAD_SHAPE::RECT );
constexpr int PAD_SHAPE_OCTAGON = altiumId( ALTIUM_PAD_SHAPE::OCTAGONAL );
constexpr int PAD_SHAPE_ROUND_RECT = altiumId( ALTIUM_PAD_SHAPE_ALT::ROUNDRECT ); ///< an alternate shape only

constexpr int PAD_MODE_SIMPLE = altiumId( ALTIUM_PAD_MODE::SIMPLE );
constexpr int PAD_MODE_TOP_MIDDLE_BOTTOM = altiumId( ALTIUM_PAD_MODE::TOP_MIDDLE_BOTTOM );
constexpr int PAD_MODE_FULL_STACK = altiumId( ALTIUM_PAD_MODE::FULL_STACK );

constexpr int MODE_RULE = altiumId( ALTIUM_MODE::RULE );
constexpr int MODE_MANUAL = altiumId( ALTIUM_MODE::MANUAL );

// The values Altium's files hold, whichever enum gives them: a change to the enums that moved one would change the
// files the writer makes, and the files it can read back
static_assert( RECORD_ARC == 1 && RECORD_PAD == 2 && RECORD_VIA == 3 && RECORD_TRACK == 4 && RECORD_TEXT == 5
               && RECORD_FILL == 6 && RECORD_REGION == 11 );
static_assert( ALTIUM_TOP == 1 && ALTIUM_BOTTOM == 32 && ALTIUM_MULTI_LAYER == 74 && ALTIUM_KEEP_OUT_LAYER == 56
               && ALTIUM_FIRST_MECHANICAL == 57 );
static_assert( PAD_SHAPE_CIRCLE == 1 && PAD_SHAPE_RECT == 2 && PAD_SHAPE_OCTAGON == 3 && PAD_SHAPE_ROUND_RECT == 9 );
static_assert( PAD_MODE_SIMPLE == 0 && PAD_MODE_TOP_MIDDLE_BOTTOM == 1 && PAD_MODE_FULL_STACK == 2 );
static_assert( MODE_RULE == 1 && MODE_MANUAL == 2 );

constexpr uint16_t FLAGS_SAVED_UNLOCKED = 0x000C;
constexpr uint16_t FLAG_TENT_TOP = 0x0020;
constexpr uint16_t FLAG_TENT_BOTTOM = 0x0040;
constexpr uint16_t FLAG_KEEPOUT = 0x0200;

int32_t toAltium( int aNanometers );


double toAltiumDouble( double aNanometers );


/// The name of an Altium layer in a region's V7_LAYER property
std::string altiumLayerName( int aLayer );


/// The layer id every primitive tail repeats, in the numbering of Altium Designer 17 and later
uint32_t v7LayerId( int aLayer );


/// The name Altium gives layer \a aNumber of the table
std::string defaultLayerName( int aNumber );


/// The first thirteen bytes every primitive starts with
void commonHeader( BYTES& aBytes, int aLayer, uint16_t aFlags, uint16_t aNet = 0xFFFF, uint16_t aComponent = 0xFFFF,
                   uint16_t aPolygon = 0xFFFF );


/**
 * Where the board is moved to before it is written, in the coordinates of the board: the same for every point, so a
 * board lies in the quadrant Altium's own boards lie in (both coordinates positive) and not where KiCad's page puts
 * it, which is y positive downward and so negative in Altium. Library footprints are written where they are.
 */
extern VECTOR2I g_exportShift;

int shiftedX( int aNanometers );

int shiftedY( int aNanometers );


VECTOR2I altiumPoint( const VECTOR2I& aPoint );


/// A deterministic stand-in for the identity every pad carries
void fillIdentity( uint8_t* aBytes, size_t aCount, const std::string& aSeed );


/// A coordinate in the text of a property: mils, to the tenth of a micro-inch Altium keeps
std::string milText( int aNanometers );


std::string degreesText( double aDegrees );


/// A number as Altium writes a float field of a record: a sign or a space, 14 digits and a four digit exponent, as in
/// " 9.00000000000000E+0001"
std::string delphiExponent( double aValue );


/// As textProperty(), but a value of any length: a rule's scope names as many objects as the rule holds
std::string longTextProperty( const std::string& aKey, const wxString& aValue );

/// A text property, in the encodings the reader looks for: Latin-1 as it is, anything else as UTF-8
std::string textProperty( const std::string& aKey, const wxString& aValue );

/// A property the reader reads as a Unicode string, of any length: the Latin-1 text and, if the text needs more or
/// holds a "|", its UTF-16 units, with aHasUnicode set so that the record says it has them
std::string unicodeProperty( const std::string& aKey, const wxString& aValue, bool& aHasUnicode );


std::string guidText( const std::string& aSeed );


/// A name for a record of a kind Altium names with eight letters, the same every time for the same seed
std::string uniqueIdText( const std::string& aSeed );

} // namespace ALTIUM_PCB_WRITING

#endif // ALTIUM_PCB_WRITING_H

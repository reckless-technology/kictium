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

#include "altium_pcb_writing.h"

#include "altium_parser_pcb.h"

#include <cmath>
#include <cstdint>
#include <string>

#include <fmt/format.h>
#include <math/vector2d.h>

#include <wx/string.h>


// The file-scope private helpers below use the namespace's names
using namespace ALTIUM_PCB_WRITING;


namespace
{

/// An Altium coordinate is a tenth of a micro-inch
constexpr double NANOMETERS_PER_ALTIUM_UNIT = 2.54;


} // namespace


namespace ALTIUM_PCB_WRITING
{

int32_t toAltium( int aNanometers )
{
    return static_cast<int32_t>( std::lround( aNanometers / NANOMETERS_PER_ALTIUM_UNIT ) );
}


double toAltiumDouble( double aNanometers )
{
    return aNanometers / NANOMETERS_PER_ALTIUM_UNIT;
}


std::string altiumLayerName( int aLayer )
{
    if( aLayer == ALTIUM_TOP )
        return "TOP";

    if( aLayer > ALTIUM_TOP && aLayer < ALTIUM_BOTTOM )
        return "MID" + std::to_string( aLayer - 1 );

    switch( aLayer )
    {
    case altiumId( ALTIUM_LAYER::BOTTOM_LAYER ): return "BOTTOM";
    case altiumId( ALTIUM_LAYER::TOP_OVERLAY ): return "TOPOVERLAY";
    case altiumId( ALTIUM_LAYER::BOTTOM_OVERLAY ): return "BOTTOMOVERLAY";
    case altiumId( ALTIUM_LAYER::TOP_PASTE ): return "TOPPASTE";
    case altiumId( ALTIUM_LAYER::BOTTOM_PASTE ): return "BOTTOMPASTE";
    case altiumId( ALTIUM_LAYER::TOP_SOLDER ): return "TOPSOLDER";
    case altiumId( ALTIUM_LAYER::BOTTOM_SOLDER ): return "BOTTOMSOLDER";
    case altiumId( ALTIUM_LAYER::KEEP_OUT_LAYER ): return "KEEPOUT";
    case altiumId( ALTIUM_LAYER::MULTI_LAYER ): return "MULTILAYER";
    default: break;
    }

    if( aLayer >= ALTIUM_FIRST_MECHANICAL && aLayer < ALTIUM_FIRST_MECHANICAL + MECHANICAL_SLOTS )
        return "MECHANICAL" + std::to_string( aLayer - ALTIUM_FIRST_MECHANICAL + 1 );

    return "MULTILAYER";
}


uint32_t v7LayerId( int aLayer )
{
    if( aLayer == 32 )
        return 0x0100FFFFu;

    if( aLayer >= 1 && aLayer <= 31 )
        return 0x01000000u + static_cast<uint32_t>( aLayer );

    if( aLayer >= 39 && aLayer <= 54 )
        return 0x01010000u + static_cast<uint32_t>( aLayer - 38 );

    if( aLayer >= 57 && aLayer <= 72 )
        return 0x01020000u + static_cast<uint32_t>( aLayer - 56 );

    switch( aLayer )
    {
    case 33: return 0x01030006u;
    case 34: return 0x01030007u;
    case 35: return 0x01030008u;
    case 36: return 0x01030009u;
    case 37: return 0x0103000Au;
    case 38: return 0x0103000Bu;
    case 55: return 0x0103000Cu;
    case 56: return 0x0103000Du;
    case 73: return 0x0103000Eu;
    default: return 0x0103000Fu;
    }
}


std::string defaultLayerName( int aNumber )
{
    static const char* const special[] = { "Drill Drawing",     "Multi-Layer", "Connections",    "Background",
                                           "DRC Error Markers", "Selections",  "Visible Grid 1", "Visible Grid 2",
                                           "Pad Holes",         "Via Holes" };

    if( aNumber == 1 )
        return "Top Layer";

    if( aNumber < 32 )
        return "Mid-Layer " + std::to_string( aNumber - 1 );

    switch( aNumber )
    {
    case 32: return "Bottom Layer";
    case 33: return "Top Overlay";
    case 34: return "Bottom Overlay";
    case 35: return "Top Paste";
    case 36: return "Bottom Paste";
    case 37: return "Top Solder";
    case 38: return "Bottom Solder";
    case 55: return "Drill Guide";
    case 56: return "Keep-Out Layer";
    default: break;
    }

    if( aNumber < 55 )
        return "Internal Plane " + std::to_string( aNumber - 38 );

    if( aNumber <= 72 )
        return "Mechanical " + std::to_string( aNumber - 56 );

    return special[aNumber - 73];
}


void commonHeader( BYTES& aBytes, int aLayer, uint16_t aFlags, uint16_t aNet, uint16_t aComponent, uint16_t aPolygon )
{
    aBytes.U8( static_cast<uint32_t>( aLayer ) );
    aBytes.U16( aFlags );
    aBytes.U16( aNet );        // 0xFFFF: none
    aBytes.U16( aPolygon );    // polygon: 0xFFFF is none
    aBytes.U16( aComponent );  // 0xFFFF: none
    aBytes.U32( 0xFFFFFFFFu ); // reserved
}


VECTOR2I g_exportShift( 0, 0 );

int shiftedX( int aNanometers )
{
    return aNanometers + g_exportShift.x;
}

int shiftedY( int aNanometers )
{
    return aNanometers + g_exportShift.y;
}


VECTOR2I altiumPoint( const VECTOR2I& aPoint )
{
    return VECTOR2I( toAltium( shiftedX( aPoint.x ) ), -toAltium( shiftedY( aPoint.y ) ) );
}


void fillIdentity( uint8_t* aBytes, size_t aCount, const std::string& aSeed )
{
    uint64_t state = 1469598103934665603ull;

    for( char character : aSeed )
    {
        state ^= static_cast<uint8_t>( character );
        state *= 1099511628211ull;
    }

    for( size_t i = 0; i < aCount; i++ )
    {
        state ^= state >> 13;
        state *= 0x9E3779B97F4A7C15ull;
        state ^= state >> 29;
        aBytes[i] = static_cast<uint8_t>( state >> 24 );
    }

    if( aCount >= 16 )
    {
        aBytes[6] = ( aBytes[6] & 0x0F ) | 0x40;
        aBytes[8] = ( aBytes[8] & 0x3F ) | 0x80;
    }
}


std::string milText( int aNanometers )
{
    int64_t units = toAltium( aNanometers );
    bool    isNegative = units < 0;
    units = std::abs( units );

    return fmt::format( "{}{}.{:04d}mil", isNegative ? "-" : "", units / 10000, units % 10000 );
}


std::string degreesText( double aDegrees )
{
    return fmt::format( "{:.9f}", aDegrees );
}


std::string delphiExponent( double aValue )
{
    std::string  text = fmt::format( "{:.14E}", std::abs( aValue ) ); // 9.00000000000000E+01
    const size_t exponentAt = text.find( 'E' );
    const char   exponentSign = text[exponentAt + 1];
    std::string  digits = text.substr( exponentAt + 2 );

    while( digits.size() < 4 )
        digits.insert( digits.begin(), '0' );

    return std::string( aValue < 0 ? "-" : " " ) + text.substr( 0, exponentAt ) + "E" + exponentSign + digits;
}


std::string unicodeProperty( const std::string& aKey, const wxString& aValue, bool& aHasUnicode )
{
    bool isLossless = true;

    // "|" ends a property and a record is one line: the plain value has "_" and a space for them, and the codes the
    // characters themselves
    if( isLatin1( aValue ) && !aValue.Contains( wxS( "|" ) ) && !aValue.Contains( wxS( "\n" ) ) )
        return "|" + aKey + "=" + ALTIUM_WRITING::toLatin1( aValue, isLossless );

    // Altium shows the codes only when there are as many of them as the plain value has characters, once it has
    // trimmed that; the plain value's letters do not matter then. So neither is cut, and both are trimmed alike
    size_t first = 0;
    size_t last = aValue.length();

    while( first < last && aValue[first].GetValue() <= ' ' )
        first++;

    while( last > first && aValue[last - 1].GetValue() <= ' ' )
        last--;

    std::string plain;
    std::string codes;

    const auto add = [&]( uint32_t aUnit )
    {
        plain.push_back( aUnit == '|' ? '_' : aUnit == '\n' ? ' ' : aUnit < 0x100 ? static_cast<char>( aUnit ) : '?' );
        codes += ( codes.empty() ? "" : "," ) + std::to_string( aUnit );
    };

    for( size_t i = first; i < last; i++ )
    {
        const uint32_t value = aValue[i].GetValue();

        if( value > 0xFFFF )
        {
            add( 0xD800 + ( ( value - 0x10000 ) >> 10 ) );
            add( 0xDC00 + ( ( value - 0x10000 ) & 0x3FF ) );
        }
        else
        {
            add( value );
        }
    }

    aHasUnicode = true;
    return "|" + aKey + "=" + plain + "|UNICODE__" + aKey + "=" + codes;
}


std::string textProperty( const std::string& aKey, const wxString& aValue )
{
    wxString clean = aValue;
    clean.Replace( wxS( "|" ), wxS( "_" ) );
    clean.Replace( wxS( "\n" ), wxS( " " ) );
    clean.Replace( wxS( "\r" ), wxS( " " ) );

    if( isLatin1( clean ) )
        return "|" + aKey + "=" + toShortLatin1( clean );

    return "|%UTF8%" + aKey + "=" + std::string( clean.utf8_str() );
}


std::string longTextProperty( const std::string& aKey, const wxString& aValue )
{
    wxString clean = aValue;
    clean.Replace( wxS( "|" ), wxS( "_" ) );
    clean.Replace( wxS( "\n" ), wxS( " " ) );
    clean.Replace( wxS( "\r" ), wxS( " " ) );

    bool isLossless = true;

    if( isLatin1( clean ) )
        return "|" + aKey + "=" + ALTIUM_WRITING::toLatin1( clean, isLossless );

    return "|%UTF8%" + aKey + "=" + std::string( clean.utf8_str() );
}


std::string guidText( const std::string& aSeed )
{
    uint8_t bytes[16];
    fillIdentity( bytes, 16, aSeed );

    std::string text = "{";

    for( int i = 0; i < 16; i++ )
    {
        text += fmt::format( "{:02X}", bytes[i] );

        if( i == 3 || i == 5 || i == 7 || i == 9 )
            text += "-";
    }

    return text + "}";
}


std::string uniqueIdText( const std::string& aSeed )
{
    uint8_t bytes[8];
    fillIdentity( bytes, 8, aSeed );

    std::string text;

    for( uint8_t byte : bytes )
        text += static_cast<char>( 'A' + byte % 26 );

    return text;
}

} // namespace ALTIUM_PCB_WRITING

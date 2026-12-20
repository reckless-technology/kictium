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

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <wx/mstream.h>
#include <wx/string.h>
#include <wx/zstream.h>

/**
 * The encodings both Altium writers share (#840): the schematic's (SchLib, SchDoc) and the board's (PcbLib, PcbDoc).
 * Each was written once per writer before; a fix to one now reaches both.
 */
namespace ALTIUM_WRITING
{
/// The longest string a record's one-byte length can give
constexpr size_t SHORT_STRING_LENGTH = 255;


/// The bytes of \a aText as Altium's single-byte records hold them: Latin-1, anything else a question mark.
/// \a aIsLossless is set false when a character was replaced.
inline std::string toLatin1( const wxString& aText, bool& aIsLossless )
{
    std::string result;
    aIsLossless = true;

    for( wxUniChar character : aText )
    {
        if( character.GetValue() < 0x100 )
        {
            result.push_back( static_cast<char>( character.GetValue() ) );
        }
        else
        {
            result.push_back( '?' );
            aIsLossless = false;
        }
    }

    return result;
}


/// toLatin1(), cut to the SHORT_STRING_LENGTH characters a one-byte length can give
inline std::string toShortLatin1( const wxString& aText )
{
    bool        isLossless = true;
    std::string text = toLatin1( aText, isLossless );

    if( text.size() > SHORT_STRING_LENGTH )
        text.resize( SHORT_STRING_LENGTH );

    return text;
}


/// True when every character of \a aText is in Latin-1, so that toLatin1() loses nothing
inline bool isLatin1( const wxString& aText )
{
    for( wxUniChar character : aText )
    {
        if( character.GetValue() > 255 )
            return false;
    }

    return true;
}


/// The low \a aCount bytes of \a aValue, least significant first
inline void appendLittleEndian( std::vector<uint8_t>& aBytes, uint32_t aValue, int aCount )
{
    for( int i = 0; i < aCount; i++ )
        aBytes.push_back( ( aValue >> ( 8 * i ) ) & 0xFF );
}


/// A growing little-endian byte buffer
class BYTES
{
public:
    BYTES& U8( uint32_t aValue )
    {
        m_bytes.push_back( static_cast<uint8_t>( aValue ) );
        return *this;
    }

    BYTES& U16( uint32_t aValue )
    {
        U8( aValue );
        U8( aValue >> 8 );
        return *this;
    }

    BYTES& U32( uint32_t aValue )
    {
        U16( aValue );
        U16( aValue >> 16 );
        return *this;
    }

    BYTES& I32( int32_t aValue ) { return U32( static_cast<uint32_t>( aValue ) ); }

    BYTES& F64( double aValue )
    {
        uint64_t bits;
        std::memcpy( &bits, &aValue, sizeof( bits ) );
        U32( static_cast<uint32_t>( bits ) );
        U32( static_cast<uint32_t>( bits >> 32 ) );
        return *this;
    }

    BYTES& Raw( const std::vector<uint8_t>& aBytes )
    {
        m_bytes.insert( m_bytes.end(), aBytes.begin(), aBytes.end() );
        return *this;
    }

    BYTES& Raw( const uint8_t* aBytes, size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aBytes, aBytes + aCount );
        return *this;
    }

    BYTES& Zeros( size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aCount, 0 );
        return *this;
    }

    /// A subrecord: its length, then its bytes
    BYTES& Block( const std::vector<uint8_t>& aPayload )
    {
        U32( static_cast<uint32_t>( aPayload.size() ) );
        return Raw( aPayload );
    }

    size_t Size() const { return m_bytes.size(); }

    const std::vector<uint8_t>& Data() const { return m_bytes; }

private:
    std::vector<uint8_t> m_bytes;
};


/// A property block: the length, then the text and a terminating zero, the length counting the zero
inline std::vector<uint8_t> propertyBlock( const std::string& aText )
{
    BYTES block;
    block.U32( static_cast<uint32_t>( aText.size() + 1 ) );
    block.Raw( reinterpret_cast<const uint8_t*>( aText.data() ), aText.size() );
    block.U8( 0 );
    return block.Data();
}


/// A binary block of the schematic files: three bytes of length and a flag byte of 1, then the bytes
inline std::vector<uint8_t> binaryBlock( const std::vector<uint8_t>& aPayload )
{
    std::vector<uint8_t> block;
    appendLittleEndian( block, static_cast<uint32_t>( aPayload.size() ) | 0x01000000, 4 );
    block.insert( block.end(), aPayload.begin(), aPayload.end() );
    return block;
}


/// A short string: a length byte and up to SHORT_STRING_LENGTH Latin-1 characters
inline void appendShortString( std::vector<uint8_t>& aBytes, const wxString& aText )
{
    std::string latin1 = toShortLatin1( aText );

    aBytes.push_back( static_cast<uint8_t>( latin1.size() ) );
    aBytes.insert( aBytes.end(), latin1.begin(), latin1.end() );
}


/// A string block of the board files: the length of the block, then a short string (appendShortString())
inline std::vector<uint8_t> stringBlock( const wxString& aText )
{
    std::vector<uint8_t> shortString;
    appendShortString( shortString, aText );

    BYTES block;
    block.U32( static_cast<uint32_t>( shortString.size() ) );
    block.Raw( shortString );
    return block.Data();
}


/// \a aSize bytes at \a aData compressed with zlib (a zlib header, the default level), as Altium keeps a stream
inline std::vector<uint8_t> zlibCompress( const void* aData, size_t aSize )
{
    wxMemoryOutputStream memory;

    {
        wxZlibOutputStream zlib( memory, -1, wxZLIB_ZLIB );
        zlib.Write( aData, aSize );
    }

    std::vector<uint8_t> result( memory.GetSize() );
    memory.CopyTo( result.data(), result.size() );
    return result;
}


inline std::vector<uint8_t> zlibCompress( const std::vector<uint8_t>& aData )
{
    return zlibCompress( aData.data(), aData.size() );
}


inline std::vector<uint8_t> zlibCompress( const std::vector<char>& aData )
{
    return zlibCompress( aData.data(), aData.size() );
}
} // namespace ALTIUM_WRITING

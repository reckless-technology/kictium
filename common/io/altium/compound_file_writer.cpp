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

#include "compound_file_writer.h"

#include <algorithm>
#include <cstring>
#include <cwctype>
#include <fstream>
#include <functional>
#include <stdexcept>

#include <wx/string.h>


namespace
{
constexpr uint32_t SECTOR_SIZE = 512;
constexpr uint32_t MINI_SECTOR_SIZE = 64;
constexpr uint32_t MINI_STREAM_CUTOFF = 4096;
constexpr uint32_t DIRECTORY_ENTRY_SIZE = 128;
constexpr uint32_t ENTRIES_PER_FAT_SECTOR = SECTOR_SIZE / 4;
constexpr uint32_t HEADER_DIFAT_ENTRIES = 109;

constexpr uint32_t FREE_SECTOR = 0xFFFFFFFF;
constexpr uint32_t END_OF_CHAIN = 0xFFFFFFFE;
constexpr uint32_t FAT_SECTOR = 0xFFFFFFFD;
constexpr uint32_t DIFAT_SECTOR = 0xFFFFFFFC;
constexpr uint32_t NO_STREAM = 0xFFFFFFFF;

constexpr uint8_t TYPE_STORAGE = 1;
constexpr uint8_t TYPE_STREAM = 2;
constexpr uint8_t TYPE_ROOT = 5;
constexpr uint8_t COLOR_RED = 0;
constexpr uint8_t COLOR_BLACK = 1;


void put16( std::vector<uint8_t>& aBuffer, size_t aOffset, uint32_t aValue )
{
    aBuffer[aOffset] = aValue & 0xFF;
    aBuffer[aOffset + 1] = ( aValue >> 8 ) & 0xFF;
}


void put32( std::vector<uint8_t>& aBuffer, size_t aOffset, uint32_t aValue )
{
    put16( aBuffer, aOffset, aValue & 0xFFFF );
    put16( aBuffer, aOffset + 2, aValue >> 16 );
}


std::u16string toUtf16( const std::string& aUtf8 )
{
    std::u16string result;

    for( size_t i = 0; i < aUtf8.size(); )
    {
        uint8_t  lead = static_cast<uint8_t>( aUtf8[i] );
        uint32_t codePoint;
        size_t   length;

        if( lead < 0x80 )
        {
            codePoint = lead;
            length = 1;
        }
        else if( ( lead >> 5 ) == 0x6 )
        {
            codePoint = lead & 0x1F;
            length = 2;
        }
        else if( ( lead >> 4 ) == 0xE )
        {
            codePoint = lead & 0x0F;
            length = 3;
        }
        else
        {
            codePoint = lead & 0x07;
            length = 4;
        }

        for( size_t k = 1; k < length && i + k < aUtf8.size(); k++ )
            codePoint = ( codePoint << 6 ) | ( static_cast<uint8_t>( aUtf8[i + k] ) & 0x3F );

        i += length;

        if( codePoint >= 0x10000 )
        {
            codePoint -= 0x10000;
            result.push_back( static_cast<char16_t>( 0xD800 + ( codePoint >> 10 ) ) );
            result.push_back( static_cast<char16_t>( 0xDC00 + ( codePoint & 0x3FF ) ) );
        }
        else
        {
            result.push_back( static_cast<char16_t>( codePoint ) );
        }
    }

    return result;
}


/// [MS-CFB] 2.6.4: shorter names first, then the upper-cased UTF-16 units
int compareNames( const std::u16string& aLeft, const std::u16string& aRight )
{
    if( aLeft.size() != aRight.size() )
        return aLeft.size() < aRight.size() ? -1 : 1;

    for( size_t i = 0; i < aLeft.size(); i++ )
    {
        char16_t left = static_cast<char16_t>( std::towupper( aLeft[i] ) );
        char16_t right = static_cast<char16_t>( std::towupper( aRight[i] ) );

        if( left != right )
            return left < right ? -1 : 1;
    }

    return 0;
}

} // namespace


struct COMPOUND_FILE_WRITER::NODE
{
    std::u16string                     m_name;
    bool                               m_isStream = false;
    std::vector<uint8_t>               m_data;
    std::vector<std::unique_ptr<NODE>> m_children;

    // Filled in by the layout
    uint32_t m_id = 0;
    uint32_t m_left = NO_STREAM;
    uint32_t m_right = NO_STREAM;
    uint32_t m_child = NO_STREAM;
    uint8_t  m_color = COLOR_BLACK;
    uint32_t m_startSector = END_OF_CHAIN;
};


COMPOUND_FILE_WRITER::COMPOUND_FILE_WRITER() :
        m_root( std::make_unique<NODE>() )
{
    m_root->m_name = u"Root Entry";
}


COMPOUND_FILE_WRITER::~COMPOUND_FILE_WRITER() = default;


COMPOUND_FILE_WRITER::NODE* COMPOUND_FILE_WRITER::findParent( const std::string& aPath, std::string& aLeafName ) const
{
    NODE*  current = m_root.get();
    size_t start = 0;

    while( true )
    {
        size_t slash = aPath.find( '/', start );

        if( slash == std::string::npos )
        {
            aLeafName = aPath.substr( start );
            return current;
        }

        std::u16string component = toUtf16( aPath.substr( start, slash - start ) );
        NODE*          next = nullptr;

        for( const std::unique_ptr<NODE>& child : current->m_children )
        {
            if( !child->m_isStream && compareNames( child->m_name, component ) == 0 )
                next = child.get();
        }

        if( !next )
            throw std::invalid_argument( "compound file: missing parent storage of " + aPath );

        current = next;
        start = slash + 1;
    }
}


COMPOUND_FILE_WRITER::NODE* COMPOUND_FILE_WRITER::findNode( const std::string& aPath ) const
{
    std::string    leaf;
    NODE*          parent = findParent( aPath, leaf );
    std::u16string name = toUtf16( leaf );

    for( const std::unique_ptr<NODE>& child : parent->m_children )
    {
        if( compareNames( child->m_name, name ) == 0 )
            return child.get();
    }

    return nullptr;
}


void COMPOUND_FILE_WRITER::AddStorage( const std::string& aPath )
{
    std::string    leaf;
    NODE*          parent = findParent( aPath, leaf );
    std::u16string name = toUtf16( leaf );

    if( name.empty() || name.size() > 31 )
        throw std::invalid_argument( "compound file: bad entry name " + leaf );

    for( const std::unique_ptr<NODE>& child : parent->m_children )
    {
        if( compareNames( child->m_name, name ) == 0 )
        {
            if( child->m_isStream )
                throw std::invalid_argument( "compound file: " + aPath + " is a stream" );

            return;
        }
    }

    std::unique_ptr<NODE> node = std::make_unique<NODE>();
    node->m_name = name;
    parent->m_children.push_back( std::move( node ) );
}


void COMPOUND_FILE_WRITER::AddStream( const std::string& aPath, const std::vector<uint8_t>& aData )
{
    std::string    leaf;
    NODE*          parent = findParent( aPath, leaf );
    std::u16string name = toUtf16( leaf );

    if( name.empty() || name.size() > 31 )
        throw std::invalid_argument( "compound file: bad entry name " + leaf );

    for( const std::unique_ptr<NODE>& child : parent->m_children )
    {
        if( compareNames( child->m_name, name ) == 0 )
            throw std::invalid_argument( "compound file: duplicate entry " + aPath );
    }

    std::unique_ptr<NODE> node = std::make_unique<NODE>();
    node->m_name = name;
    node->m_isStream = true;
    node->m_data = aData;
    parent->m_children.push_back( std::move( node ) );
}


std::vector<uint8_t> COMPOUND_FILE_WRITER::ToBuffer() const
{
    // 1. Number the entries and link each storage's children into a balanced red-black tree.
    std::vector<NODE*> entries;

    std::function<void( NODE* )> number = [&]( NODE* aStorage )
    {
        std::vector<NODE*> children;

        for( const std::unique_ptr<NODE>& child : aStorage->m_children )
            children.push_back( child.get() );

        std::sort( children.begin(), children.end(),
                   []( const NODE* aLeft, const NODE* aRight )
                   {
                       return compareNames( aLeft->m_name, aRight->m_name ) < 0;
                   } );

        for( NODE* child : children )
        {
            child->m_id = static_cast<uint32_t>( entries.size() );
            entries.push_back( child );
        }

        // A perfectly balanced tree is a valid red-black tree when its partly filled bottom level,
        // if any, is red and every other node black.
        size_t levels = 0;

        for( size_t count = children.size(); count > 0; count >>= 1 )
            levels++;

        bool isComplete = children.size() == ( ( size_t( 1 ) << levels ) - 1 );

        std::function<uint32_t( int, int, size_t )> link = [&]( int aLow, int aHigh, size_t aDepth ) -> uint32_t
        {
            if( aLow > aHigh )
                return NO_STREAM;

            int   middle = ( aLow + aHigh + 1 ) / 2;
            NODE* node = children[middle];

            node->m_color = ( !isComplete && aDepth == levels ) ? COLOR_RED : COLOR_BLACK;
            node->m_left = link( aLow, middle - 1, aDepth + 1 );
            node->m_right = link( middle + 1, aHigh, aDepth + 1 );
            return node->m_id;
        };

        aStorage->m_child = link( 0, static_cast<int>( children.size() ) - 1, 1 );

        for( NODE* child : children )
        {
            if( !child->m_isStream )
                number( child );
        }
    };

    m_root->m_id = 0;
    entries.push_back( m_root.get() );
    number( m_root.get() );

    // 2. Split the streams between the mini stream and the regular sectors.
    std::vector<uint8_t>  miniStream;
    std::vector<uint32_t> miniFat;
    uint32_t              bigSectorCount = 0;

    for( NODE* entry : entries )
    {
        if( !entry->m_isStream || entry->m_data.empty() )
            continue;

        if( entry->m_data.size() < MINI_STREAM_CUTOFF )
        {
            uint32_t count = ( entry->m_data.size() + MINI_SECTOR_SIZE - 1 ) / MINI_SECTOR_SIZE;
            entry->m_startSector = static_cast<uint32_t>( miniFat.size() );

            for( uint32_t i = 0; i < count; i++ )
                miniFat.push_back( i + 1 < count ? entry->m_startSector + i + 1 : END_OF_CHAIN );

            miniStream.insert( miniStream.end(), entry->m_data.begin(), entry->m_data.end() );
            miniStream.resize( miniFat.size() * MINI_SECTOR_SIZE, 0 );
        }
        else
        {
            bigSectorCount += ( entry->m_data.size() + SECTOR_SIZE - 1 ) / SECTOR_SIZE;
        }
    }

    // 3. Lay the sectors out: directory, mini FAT, mini stream, big streams, FAT, DIFAT.
    const uint32_t directorySectors = ( entries.size() + 3 ) / 4;
    const uint32_t miniFatSectors = ( miniFat.size() + ENTRIES_PER_FAT_SECTOR - 1 ) / ENTRIES_PER_FAT_SECTOR;
    const uint32_t miniStreamSectors = ( miniStream.size() + SECTOR_SIZE - 1 ) / SECTOR_SIZE;
    const uint32_t dataSectors = directorySectors + miniFatSectors + miniStreamSectors + bigSectorCount;

    uint32_t fatSectors = 0;
    uint32_t difatSectors = 0;

    while( fatSectors * ENTRIES_PER_FAT_SECTOR < dataSectors + fatSectors + difatSectors )
    {
        fatSectors++;
        difatSectors = fatSectors > HEADER_DIFAT_ENTRIES ? ( fatSectors - HEADER_DIFAT_ENTRIES + ENTRIES_PER_FAT_SECTOR
                                                             - 2 ) / ( ENTRIES_PER_FAT_SECTOR - 1 )
                                                         : 0;
    }

    const uint32_t totalSectors = dataSectors + fatSectors + difatSectors;
    const uint32_t directoryStart = 0;
    const uint32_t miniFatStart = directoryStart + directorySectors;
    const uint32_t miniStreamStart = miniFatStart + miniFatSectors;
    const uint32_t bigStart = miniStreamStart + miniStreamSectors;
    const uint32_t fatStart = bigStart + bigSectorCount;
    const uint32_t difatStart = fatStart + fatSectors;

    std::vector<uint32_t> fat( static_cast<size_t>( fatSectors ) * ENTRIES_PER_FAT_SECTOR, FREE_SECTOR );

    auto chain = [&]( uint32_t aStart, uint32_t aCount )
    {
        for( uint32_t i = 0; i < aCount; i++ )
            fat[aStart + i] = i + 1 < aCount ? aStart + i + 1 : END_OF_CHAIN;
    };

    chain( directoryStart, directorySectors );
    chain( miniFatStart, miniFatSectors );
    chain( miniStreamStart, miniStreamSectors );

    std::vector<uint8_t> file( static_cast<size_t>( totalSectors + 1 ) * SECTOR_SIZE, 0 );
    auto                 sectorOffset = [&]( uint32_t aSector )
    {
        return static_cast<size_t>( aSector + 1 ) * SECTOR_SIZE;
    };

    uint32_t nextBigSector = bigStart;

    for( NODE* entry : entries )
    {
        if( !entry->m_isStream || entry->m_data.size() < MINI_STREAM_CUTOFF )
            continue;

        uint32_t count = ( entry->m_data.size() + SECTOR_SIZE - 1 ) / SECTOR_SIZE;
        entry->m_startSector = nextBigSector;
        chain( nextBigSector, count );
        std::memcpy( &file[sectorOffset( nextBigSector )], entry->m_data.data(), entry->m_data.size() );
        nextBigSector += count;
    }

    for( uint32_t i = 0; i < fatSectors; i++ )
        fat[fatStart + i] = FAT_SECTOR;

    for( uint32_t i = 0; i < difatSectors; i++ )
        fat[difatStart + i] = DIFAT_SECTOR;

    // 4. The sections.
    for( size_t i = 0; i < entries.size(); i++ )
    {
        const NODE* entry = entries[i];
        size_t      offset = sectorOffset( directoryStart ) + i * DIRECTORY_ENTRY_SIZE;

        for( size_t k = 0; k < entry->m_name.size(); k++ )
            put16( file, offset + 2 * k, entry->m_name[k] );

        put16( file, offset + 64, static_cast<uint32_t>( ( entry->m_name.size() + 1 ) * 2 ) );
        file[offset + 66] = entry == m_root.get() ? TYPE_ROOT : ( entry->m_isStream ? TYPE_STREAM : TYPE_STORAGE );
        file[offset + 67] = entry->m_color;
        put32( file, offset + 68, entry->m_left );
        put32( file, offset + 72, entry->m_right );
        put32( file, offset + 76, entry->m_child );

        uint32_t start = entry->m_isStream ? entry->m_startSector : 0;
        uint64_t size = entry->m_data.size();

        if( entry == m_root.get() )
        {
            start = miniStreamSectors ? miniStreamStart : END_OF_CHAIN;
            size = miniStream.size();
        }

        put32( file, offset + 116, start );
        put32( file, offset + 120, static_cast<uint32_t>( size ) );
    }

    for( size_t i = entries.size(); i < static_cast<size_t>( directorySectors ) * 4; i++ )
    {
        size_t offset = sectorOffset( directoryStart ) + i * DIRECTORY_ENTRY_SIZE;

        put32( file, offset + 68, NO_STREAM );
        put32( file, offset + 72, NO_STREAM );
        put32( file, offset + 76, NO_STREAM );
    }

    for( size_t i = 0; i < miniFatSectors * ENTRIES_PER_FAT_SECTOR; i++ )
        put32( file, sectorOffset( miniFatStart ) + i * 4, i < miniFat.size() ? miniFat[i] : FREE_SECTOR );

    if( !miniStream.empty() )
        std::memcpy( &file[sectorOffset( miniStreamStart )], miniStream.data(), miniStream.size() );

    for( size_t i = 0; i < fat.size(); i++ )
        put32( file, sectorOffset( fatStart ) + i * 4, fat[i] );

    for( uint32_t d = 0; d < difatSectors; d++ )
    {
        size_t offset = sectorOffset( difatStart + d );

        for( uint32_t k = 0; k < ENTRIES_PER_FAT_SECTOR - 1; k++ )
        {
            uint32_t fatIndex = HEADER_DIFAT_ENTRIES + d * ( ENTRIES_PER_FAT_SECTOR - 1 ) + k;
            put32( file, offset + k * 4, fatIndex < fatSectors ? fatStart + fatIndex : FREE_SECTOR );
        }

        put32( file, offset + ( ENTRIES_PER_FAT_SECTOR - 1 ) * 4,
               d + 1 < difatSectors ? difatStart + d + 1 : END_OF_CHAIN );
    }

    static const uint8_t signature[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
    std::memcpy( file.data(), signature, sizeof( signature ) );
    put16( file, 24, 0x003E ); // minor version
    put16( file, 26, 3 );      // major version
    put16( file, 28, 0xFFFE ); // little endian
    put16( file, 30, 9 );      // sector shift
    put16( file, 32, 6 );      // mini sector shift
    put32( file, 44, fatSectors );
    put32( file, 48, directoryStart );
    put32( file, 56, MINI_STREAM_CUTOFF );
    put32( file, 60, miniFatSectors ? miniFatStart : END_OF_CHAIN );
    put32( file, 64, miniFatSectors );
    put32( file, 68, difatSectors ? difatStart : END_OF_CHAIN );
    put32( file, 72, difatSectors );

    for( uint32_t i = 0; i < HEADER_DIFAT_ENTRIES; i++ )
        put32( file, 76 + i * 4, i < fatSectors ? fatStart + i : FREE_SECTOR );

    return file;
}


void COMPOUND_FILE_WRITER::Write( const wxString& aFilePath ) const
{
    std::vector<uint8_t> buffer = ToBuffer();
    std::ofstream        output( aFilePath.ToStdString(), std::ios::binary | std::ios::trunc );

    output.write( reinterpret_cast<const char*>( buffer.data() ), static_cast<std::streamsize>( buffer.size() ) );
    output.close();

    if( !output )
        throw std::runtime_error( "compound file: cannot write " + aFilePath.ToStdString() );
}


namespace
{
/// The length of a name in the UTF-16 units a storage's name is limited in
size_t utf16Units( const wxString& aText )
{
    size_t units = 0;

    for( wxUniChar character : aText )
        units += character.GetValue() > 0xFFFF ? 2 : 1;

    return units;
}


std::string upperKey( const wxString& aKey )
{
    return std::string( aKey.Upper().utf8_str() );
}
} // namespace


wxString COMPOUND_STORAGE_KEYS::Sanitize( const wxString& aName, bool aAsciiOnly )
{
    wxString key;

    for( wxUniChar character : aName )
    {
        unsigned long code = character.GetValue();

        bool isForbidden =
                code < 32 || code == 127 || code == '/' || code == '\\' || code == ':' || code == '!' || code == ';';

        if( isForbidden || ( aAsciiOnly && code > 126 ) )
            key += wxS( '_' );
        else
            key += character;
    }

    // Cut at a character, never between the two units of a surrogate pair
    while( utf16Units( key ) > 31 )
        key.RemoveLast();

    return key.empty() ? wxString( wxS( "_" ) ) : key;
}


COMPOUND_STORAGE_KEYS::COMPOUND_STORAGE_KEYS( const std::vector<std::string>& aReservedNames, bool aAsciiOnly ) :
        m_asciiOnly( aAsciiOnly )
{
    for( const std::string& name : aReservedNames )
        m_taken.insert( upperKey( wxString::FromUTF8( name.c_str() ) ) );
}


std::string COMPOUND_STORAGE_KEYS::KeyFor( const wxString& aName )
{
    wxString base = Sanitize( aName, m_asciiOnly );
    wxString key = base;

    for( int suffix = 2; m_taken.count( upperKey( key ) ); suffix++ )
    {
        wxString tail = wxString::Format( wxS( "_%d" ), suffix );
        wxString head = base;

        while( utf16Units( head ) + tail.length() > 31 )
            head.RemoveLast();

        key = head + tail;
    }

    m_taken.insert( upperKey( key ) );
    return std::string( key.utf8_str() );
}

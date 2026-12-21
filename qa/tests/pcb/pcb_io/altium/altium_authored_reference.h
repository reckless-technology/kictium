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
 * @file altium_authored_reference.h
 *
 * Reading the files Altium Designer itself wrote (`qa/data/pcb/plugins/altium/altium-authored/`, made for #940), to
 * compare what the writers produce with them stream by stream.
 */

#ifndef ALTIUM_AUTHORED_REFERENCE_H
#define ALTIUM_AUTHORED_REFERENCE_H

#include <pcb_utils/board_test_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <common/io/altium/altium_binary_parser.h>
#include <compoundfilereader.h>

#include <wx/ffile.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>


namespace ALTIUM_AUTHORED
{

/// The bytes of one of Altium's own files
inline std::vector<char> BytesOfFile( const std::string& aName )
{
    const wxString path =
            wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/altium-authored/" + aName );
    wxFFile file( path, wxS( "rb" ) );
    BOOST_REQUIRE_MESSAGE( file.IsOpened(), "cannot open " << aName );

    std::vector<char> bytes( static_cast<size_t>( file.Length() ) );
    BOOST_REQUIRE_EQUAL( file.Read( bytes.data(), bytes.size() ), bytes.size() );
    return bytes;
}


/// One of Altium's own files, held open
struct REFERENCE_FILE
{
    explicit REFERENCE_FILE( const std::string& aName ) :
            m_bytes( BytesOfFile( aName ) ),
            m_file( m_bytes.data(), m_bytes.size() )
    {
    }

    std::vector<char>    m_bytes;
    ALTIUM_COMPOUND_FILE m_file;
};


/// What a compound file holds: the paths of its streams ("Storage/Stream") and of its storages
struct LISTING
{
    std::set<std::string> m_streams;
    std::set<std::string> m_storages;
};


inline LISTING ListingOf( const ALTIUM_COMPOUND_FILE& aFile )
{
    LISTING                        listing;
    const CFB::CompoundFileReader& reader = aFile.GetCompoundFileReader();

    reader.EnumFiles( reader.GetRootEntry(), -1,
                      [&]( const CFB::COMPOUND_FILE_ENTRY* aEntry, const CFB::utf16string& aDirectory, int ) -> int
                      {
                          std::string path;

                          // The directory is the storage names joined by newlines; all of them are ASCII
                          for( uint16_t character : aDirectory )
                              path += character == '\n' ? '/' : static_cast<char>( character );

                          if( !path.empty() )
                              path += '/';

                          for( int i = 0; i < aEntry->nameLen / 2 - 1; i++ )
                              path += static_cast<char>( aEntry->name[i] );

                          ( reader.IsStream( aEntry ) ? listing.m_streams : listing.m_storages ).insert( path );
                          return 0;
                      } );

    return listing;
}


/// A stream's bytes, found by its path ("Storage/Stream"); the test fails when there is none
inline std::vector<uint8_t> StreamBytes( const ALTIUM_COMPOUND_FILE& aFile, const std::string& aPath )
{
    std::vector<std::string> parts;
    size_t                   start = 0;

    for( size_t slash = aPath.find( '/' ); slash != std::string::npos; slash = aPath.find( '/', start ) )
    {
        parts.push_back( aPath.substr( start, slash - start ) );
        start = slash + 1;
    }

    parts.push_back( aPath.substr( start ) );

    const CFB::COMPOUND_FILE_ENTRY* entry = aFile.FindStream( parts );
    BOOST_REQUIRE_MESSAGE( entry, "no stream " << aPath );

    std::vector<uint8_t> bytes( static_cast<size_t>( entry->size ) );

    if( entry->size > 0 )
        aFile.GetCompoundFileReader().ReadFile( entry, 0, reinterpret_cast<char*>( bytes.data() ), entry->size );

    return bytes;
}


inline uint32_t U32At( const std::vector<uint8_t>& aBytes, size_t aOffset )
{
    BOOST_REQUIRE_LE( aOffset + 4, aBytes.size() );
    return aBytes[aOffset] | ( aBytes[aOffset + 1] << 8 ) | ( aBytes[aOffset + 2] << 16 )
           | ( static_cast<uint32_t>( aBytes[aOffset + 3] ) << 24 );
}


/// The blocks of a record, each with its length in front: \a aBlockCount of them from \a aAt, which is moved past them
inline std::vector<std::vector<uint8_t>> BlocksAt( const std::vector<uint8_t>& aBytes, size_t& aAt, int aBlockCount )
{
    std::vector<std::vector<uint8_t>> blocks;

    for( int i = 0; i < aBlockCount; i++ )
    {
        const uint32_t length = U32At( aBytes, aAt );
        BOOST_REQUIRE_LE( aAt + 4 + length, aBytes.size() );
        blocks.emplace_back( aBytes.begin() + aAt + 4, aBytes.begin() + aAt + 4 + length );
        aAt += 4 + length;
    }

    return blocks;
}


/// The text of a "|KEY=VALUE|" property block (its terminating zero dropped) as a map of its keys
inline std::map<std::string, std::string> PropertiesOf( const std::vector<uint8_t>& aBlock )
{
    std::map<std::string, std::string> properties;
    const std::string                  text( aBlock.begin(), aBlock.end() - ( aBlock.empty() ? 0 : 1 ) );
    size_t                             start = 0;

    while( start <= text.size() )
    {
        const size_t      end = std::min( text.find( '|', start ), text.size() );
        const std::string field = text.substr( start, end - start );
        const size_t      equals = field.find( '=' );

        if( equals != std::string::npos )
            properties[field.substr( 0, equals )] = field.substr( equals + 1 );

        start = end + 1;
    }

    return properties;
}


/// Altium names a thing by eight random capital letters; one of those in a stream is replaced by eight Xs so that
/// two files written at different times can be compared
inline std::string WithoutRandomIdentifiers( std::vector<uint8_t> aBytes, const std::string& aKey )
{
    std::string text( aBytes.begin(), aBytes.end() );

    for( size_t at = text.find( aKey ); at != std::string::npos; at = text.find( aKey, at + 1 ) )
    {
        const size_t valueAt = at + aKey.size();

        for( size_t i = 0; i < 8 && valueAt + i < text.size(); i++ )
            text[valueAt + i] = 'X';
    }

    return text;
}

} // namespace ALTIUM_AUTHORED

#endif // ALTIUM_AUTHORED_REFERENCE_H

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
 * @file test_compound_file_writer.cpp
 *
 * The compound file writer, read back with the reader the Altium importers use and, where Python's
 * olefile is installed, with that.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <common/io/altium/altium_binary_parser.h>
#include <common/io/altium/compound_file_writer.h>

#include <compoundfilereader.h>

#include <wx/filefn.h>
#include <wx/filename.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <set>


namespace
{

std::vector<uint8_t> makeData( size_t aSize, unsigned aSeed )
{
    std::vector<uint8_t> data( aSize );
    uint32_t             state = 2463534242u + aSeed;

    for( uint8_t& byte : data )
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        byte = static_cast<uint8_t>( state );
    }

    return data;
}


std::vector<uint8_t> readStream( const ALTIUM_COMPOUND_FILE& aFile, const std::vector<std::string>& aPath )
{
    const CFB::COMPOUND_FILE_ENTRY* entry = aFile.FindStream( aPath );

    if( !entry )
        return { 0xFF, 0xFE, 0xFD }; // never equal to any stream in these tests

    ALTIUM_BINARY_PARSER parser( aFile, entry );
    std::vector<uint8_t> data;

    while( parser.GetRemainingBytes() > 0 )
        data.push_back( parser.Read<uint8_t>() );

    return data;
}


/// Run the file through olefile, when it is installed: it lists the streams and prints their sizes and checksums
bool olefileAvailable()
{
#ifdef _WIN32
    return false;
#else
    return std::system( "python3 -I -c 'import olefile' > /dev/null 2>&1" ) == 0;
#endif
}


uint32_t checksum( const std::vector<uint8_t>& aData )
{
    uint32_t sum = 2166136261u;

    for( uint8_t byte : aData )
        sum = ( sum ^ byte ) * 16777619u;

    return sum;
}

} // namespace


BOOST_AUTO_TEST_SUITE( CompoundFileWriter )


BOOST_AUTO_TEST_CASE( EmptyFile )
{
    COMPOUND_FILE_WRITER writer;
    std::vector<uint8_t> buffer = writer.ToBuffer();
    ALTIUM_COMPOUND_FILE reader( buffer.data(), buffer.size() );

    BOOST_CHECK( reader.GetCompoundFileReader().GetRootEntry() != nullptr );
    BOOST_CHECK_EQUAL( buffer.size() % 512, 0u );
}


BOOST_AUTO_TEST_CASE( StreamSizesAroundTheMiniStreamCutoff )
{
    // Zero, one sector either side of the 64-byte mini sectors and of the 4096-byte cutoff
    const std::vector<size_t> sizes = { 0, 1, 63, 64, 65, 511, 512, 513, 4095, 4096, 4097, 8192, 100000 };

    COMPOUND_FILE_WRITER writer;

    for( size_t i = 0; i < sizes.size(); i++ )
        writer.AddStream( "s" + std::to_string( i ), makeData( sizes[i], i ) );

    std::vector<uint8_t> buffer = writer.ToBuffer();
    ALTIUM_COMPOUND_FILE reader( buffer.data(), buffer.size() );

    for( size_t i = 0; i < sizes.size(); i++ )
    {
        BOOST_CHECK_MESSAGE( readStream( reader, { "s" + std::to_string( i ) } ) == makeData( sizes[i], i ),
                             "stream of " << sizes[i] << " bytes" );
    }
}


BOOST_AUTO_TEST_CASE( NestedStoragesAndManyEntries )
{
    COMPOUND_FILE_WRITER writer;

    // Enough siblings to need several directory sectors and a red-black tree several levels deep
    for( int i = 0; i < 300; i++ )
    {
        std::string storage = "Part " + std::to_string( i * 7919 % 1000 );
        writer.AddStorage( storage );
        writer.AddStream( storage + "/Data", makeData( 50 + i * 13, i ) );
        writer.AddStream( storage + "/PinFrac", makeData( 10, i ) );
    }

    writer.AddStorage( "Outer" );
    writer.AddStorage( "Outer/Inner" );
    writer.AddStream( "Outer/Inner/Deep", makeData( 5000, 1 ) );

    std::vector<uint8_t> buffer = writer.ToBuffer();
    ALTIUM_COMPOUND_FILE reader( buffer.data(), buffer.size() );

    for( int i = 0; i < 300; i++ )
    {
        std::string storage = "Part " + std::to_string( i * 7919 % 1000 );

        BOOST_CHECK( readStream( reader, { storage, "Data" } ) == makeData( 50 + i * 13, i ) );
        BOOST_CHECK( readStream( reader, { storage, "PinFrac" } ) == makeData( 10, i ) );
    }

    BOOST_CHECK( readStream( reader, { "Outer", "Inner", "Deep" } ) == makeData( 5000, 1 ) );

    // The importer's own enumeration of a library's symbol storages finds each of them
    BOOST_CHECK_EQUAL( reader.GetLibSymbols( nullptr ).size(), 300u );
}


BOOST_AUTO_TEST_CASE( LargeStreamNeedsDifat )
{
    // Over 109 FAT sectors (7 MB) takes the header's DIFAT list and then DIFAT sectors
    COMPOUND_FILE_WRITER writer;
    writer.AddStream( "Big", makeData( 12 * 1000 * 1000, 3 ) );
    writer.AddStream( "Small", makeData( 100, 4 ) );

    std::vector<uint8_t> buffer = writer.ToBuffer();
    ALTIUM_COMPOUND_FILE reader( buffer.data(), buffer.size() );

    BOOST_CHECK( readStream( reader, { "Big" } ) == makeData( 12 * 1000 * 1000, 3 ) );
    BOOST_CHECK( readStream( reader, { "Small" } ) == makeData( 100, 4 ) );
}


BOOST_AUTO_TEST_CASE( RejectsBadNames )
{
    COMPOUND_FILE_WRITER writer;

    BOOST_CHECK_THROW( writer.AddStream( "a/b", {} ), std::invalid_argument );
    BOOST_CHECK_THROW( writer.AddStorage( std::string( 32, 'x' ) ), std::invalid_argument );

    writer.AddStream( "dup", {} );
    BOOST_CHECK_THROW( writer.AddStream( "DUP", {} ), std::invalid_argument );
}


BOOST_AUTO_TEST_CASE( ReadBackWithOlefile )
{
    if( !olefileAvailable() )
    {
        BOOST_TEST_MESSAGE( "Python olefile is not installed: cross-check skipped" );
        return;
    }

    COMPOUND_FILE_WRITER                        writer;
    std::map<std::string, std::vector<uint8_t>> expected;

    for( int i = 0; i < 40; i++ )
    {
        std::string storage = "Part " + std::to_string( i );
        writer.AddStorage( storage );

        std::vector<uint8_t> small = makeData( 20 + i * 100, i );
        std::vector<uint8_t> large = makeData( 4000 + i * 700, i + 100 );

        writer.AddStream( storage + "/Data", small );
        writer.AddStream( storage + "/Large", large );
        expected[storage + "/Data"] = small;
        expected[storage + "/Large"] = large;
    }

    wxFileName path( wxFileName::GetTempDir(), wxS( "kictium_cfb_writer_check.cfb" ) );
    writer.Write( path.GetFullPath() );

    // Print "path size checksum" for every stream, with the same FNV-1a sum
    std::string script = "import olefile,sys\n"
                         "o=olefile.OleFileIO(sys.argv[1])\n"
                         "for e in o.listdir(streams=True,storages=False):\n"
                         "    d=o.openstream(e).read();h=2166136261\n"
                         "    for b in d: h=((h^b)*16777619)&0xFFFFFFFF\n"
                         "    print('/'.join(e),len(d),h)\n";
    wxFileName  scriptPath( wxFileName::GetTempDir(), wxS( "kictium_cfb_writer_check.py" ) );

    {
        std::ofstream out( scriptPath.GetFullPath().ToStdString() );
        out << script;
    }

    wxFileName  resultPath( wxFileName::GetTempDir(), wxS( "kictium_cfb_writer_check.txt" ) );
    std::string command = "python3 -I '" + scriptPath.GetFullPath().ToStdString() + "' '"
                          + path.GetFullPath().ToStdString() + "' > '" + resultPath.GetFullPath().ToStdString() + "'";

    BOOST_REQUIRE_EQUAL( std::system( command.c_str() ), 0 );

    std::ifstream result( resultPath.GetFullPath().ToStdString() );
    std::string   name;
    size_t        size;
    uint32_t      sum;
    size_t        seen = 0;
    std::string   line;

    while( std::getline( result, line ) )
    {
        // names contain a space, so take the two numbers from the end
        size_t lastSpace = line.rfind( ' ' );
        size_t sizeSpace = line.rfind( ' ', lastSpace - 1 );

        name = line.substr( 0, sizeSpace );
        size = std::stoul( line.substr( sizeSpace + 1, lastSpace - sizeSpace - 1 ) );
        sum = static_cast<uint32_t>( std::stoul( line.substr( lastSpace + 1 ) ) );

        BOOST_REQUIRE( expected.count( name ) );
        BOOST_CHECK_EQUAL( size, expected[name].size() );
        BOOST_CHECK_EQUAL( sum, checksum( expected[name] ) );
        seen++;
    }

    BOOST_CHECK_EQUAL( seen, expected.size() );

    wxRemoveFile( path.GetFullPath() );
    wxRemoveFile( scriptPath.GetFullPath() );
    wxRemoveFile( resultPath.GetFullPath() );
}


BOOST_AUTO_TEST_CASE( StorageKeysShortenLongNames )
{
    COMPOUND_STORAGE_KEYS keys( { "FileHeader" } );

    wxString longName = wxS( "A name over thirty-one characters long, 0.5mm" );
    wxString key = wxString::FromUTF8( keys.KeyFor( longName ).c_str() );

    BOOST_CHECK_EQUAL( key.length(), 31u );
    BOOST_CHECK( longName.StartsWith( key ) );

    // A name that fits is its own key
    BOOST_CHECK_EQUAL( keys.KeyFor( wxS( "Short" ) ), "Short" );
}


BOOST_AUTO_TEST_CASE( StorageKeysReplaceEachForbiddenCharacter )
{
    for( const char* forbidden : { "/", "\\", ":", "!", ";" } )
    {
        COMPOUND_STORAGE_KEYS keys( {} );
        std::string           key = keys.KeyFor( wxString( "A" ) + forbidden + "B" );

        BOOST_CHECK_EQUAL( key, "A_B" );

        // And the writer accepts the key
        COMPOUND_FILE_WRITER file;
        BOOST_CHECK_NO_THROW( file.AddStorage( key ) );
    }
}


BOOST_AUTO_TEST_CASE( StorageKeysStayDistinct )
{
    COMPOUND_STORAGE_KEYS keys( { "Library" } );

    // Two names that shorten to the same 31 characters, one that differs only in case, an empty one, two that
    // sanitize to the same text, and one that is the file's own entry
    std::vector<wxString> names = { wxS( "A name over thirty-one characters long, 0.5mm" ),
                                    wxS( "A name over thirty-one characters long, 0.6mm" ),
                                    wxS( "a name over thirty-one characters long, 0.7mm" ),
                                    wxS( "" ),
                                    wxS( "" ),
                                    wxS( "R/C" ),
                                    wxS( "R:C" ),
                                    wxS( "library" ) };

    std::set<std::string> seen;
    COMPOUND_FILE_WRITER  file;

    for( const wxString& name : names )
    {
        std::string key = keys.KeyFor( name );
        BOOST_CHECK_LE( wxString::FromUTF8( key.c_str() ).length(), 31u );
        BOOST_CHECK( !key.empty() );
        BOOST_CHECK( seen.insert( std::string( wxString::FromUTF8( key.c_str() ).Upper().utf8_str() ) ).second );
        BOOST_CHECK_NO_THROW( file.AddStorage( key ) );
    }

    // The reserved name was never handed out as a key, and every name got a key of its own
    BOOST_CHECK_EQUAL( seen.size(), names.size() );
    BOOST_CHECK_NE( keys.KeyFor( wxS( "Library" ) ), "Library" );
}


BOOST_AUTO_TEST_SUITE_END()

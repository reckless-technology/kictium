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
 * @file test_altium_damaged_boards.cpp
 *
 * Boards and libraries that are damaged: the import ends with a message, never in a crash or a loop (#1214). The files
 * are made here, by writing a small board and changing a few of its bytes.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <pcb/pcb_io/altium/altium_parser_pcb.h>
#include <pcb/pcb_io/altium/altium_pcbdoc_writer.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include <board.h>
#include <io/altium/altium_binary_parser.h>
#include <ki_exception.h>
#include <netinfo.h>
#include <pcb_track.h>

#include <compoundfilereader.h>

#include <wx/filename.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>


namespace
{

constexpr int MM = 1000000;


/// A four-layer board with a track on the bottom layer
std::unique_ptr<BOARD> smallBoard()
{
    std::unique_ptr<BOARD> board = std::make_unique<BOARD>();
    board->SetCopperLayerCount( 4 );
    board->SetLayerName( B_Cu, wxS( "Signal Bottom" ) );

    // Without a net the import would make a graphic line of the track
    NETINFO_ITEM* net = new NETINFO_ITEM( board.get(), wxS( "NET" ) );
    board->Add( net );

    PCB_TRACK* track = new PCB_TRACK( board.get() );
    track->SetLayer( B_Cu );
    track->SetStart( VECTOR2I( 10 * MM, 10 * MM ) );
    track->SetEnd( VECTOR2I( 20 * MM, 10 * MM ) );
    track->SetWidth( MM / 4 );
    track->SetNet( net );
    board->Add( track );
    return board;
}


std::vector<uint8_t> written( BOARD& aBoard )
{
    return ALTIUM_PCBDOC_WRITER().Serialize( aBoard );
}


/// Replace the one place in \a aBytes that reads \a aFrom by \a aTo, which is as long
void patch( std::vector<uint8_t>& aBytes, const std::string& aFrom, const std::string& aTo )
{
    BOOST_REQUIRE_EQUAL( aFrom.size(), aTo.size() );

    auto first = std::search( aBytes.begin(), aBytes.end(), aFrom.begin(), aFrom.end() );
    BOOST_REQUIRE_MESSAGE( first != aBytes.end(), "not in the file: " + aFrom );
    BOOST_REQUIRE( std::search( first + 1, aBytes.end(), aFrom.begin(), aFrom.end() ) == aBytes.end() );

    std::copy( aTo.begin(), aTo.end(), first );
}


std::unique_ptr<BOARD> load( const std::vector<uint8_t>& aBytes )
{
    const wxString path = wxFileName( wxFileName::GetTempDir(), wxS( "kictium_damaged.PcbDoc" ) ).GetFullPath();

    FILE* file = std::fopen( path.fn_str(), "wb" );
    BOOST_REQUIRE( file );
    BOOST_REQUIRE_EQUAL( std::fwrite( aBytes.data(), 1, aBytes.size(), file ), aBytes.size() );
    std::fclose( file );

    return PCB_IO_ALTIUM_DESIGNER().LoadBoard( path, nullptr );
}

/// Little-endian bytes of one record, for the parsers of single records
class RECORD
{
public:
    template <typename T>
    RECORD& Put( T aValue )
    {
        const char* bytes = reinterpret_cast<const char*>( &aValue );
        m_bytes.insert( m_bytes.end(), bytes, bytes + sizeof( T ) );
        return *this;
    }

    RECORD& Zeros( size_t aCount )
    {
        m_bytes.insert( m_bytes.end(), aCount, 0 );
        return *this;
    }

    RECORD& Properties( const std::string& aText )
    {
        Put<uint32_t>( static_cast<uint32_t>( aText.size() + 1 ) );
        m_bytes.insert( m_bytes.end(), aText.begin(), aText.end() );
        return Zeros( 1 );
    }

    ALTIUM_BINARY_PARSER Parser() const
    {
        std::unique_ptr<char[]> content = std::make_unique<char[]>( m_bytes.size() );
        std::copy( m_bytes.begin(), m_bytes.end(), content.get() );
        return ALTIUM_BINARY_PARSER( content, m_bytes.size() );
    }

private:
    std::vector<char> m_bytes;
};


/// A region's record up to its outline, with \a aHoles holes
RECORD region( uint16_t aHoles )
{
    RECORD body;
    body.Zeros( 3 ).Put<uint16_t>( 0 ).Put<uint16_t>( 0 ).Put<uint16_t>( 0 ).Zeros( 5 ).Put( aHoles ).Zeros( 2 );
    body.Properties( "|KIND=0" );
    return body;
}


/// \a aBody as a record of type \a aType
RECORD framed( ALTIUM_RECORD aType, RECORD aBody )
{
    ALTIUM_BINARY_PARSER parser = aBody.Parser();
    RECORD               record;
    record.Put( static_cast<uint8_t>( aType ) ).Put( static_cast<uint32_t>( parser.GetRemainingBytes() ) );

    while( parser.GetRemainingBytes() > 0 )
        record.Put( parser.Read<uint8_t>() );

    return record;
}


/// Empty if \a aBytes import or are refused with a message, else what came out of the import instead
std::string outcome( const std::vector<uint8_t>& aBytes )
{
    try
    {
        load( aBytes );
    }
    catch( const IO_ERROR& )
    {
    }
    catch( const std::exception& e )
    {
        return e.what()[0] ? e.what() : "an exception with no message";
    }

    return std::string();
}


uint32_t u32At( const std::vector<uint8_t>& aBytes, size_t aOffset )
{
    uint32_t value = 0;
    std::memcpy( &value, &aBytes.at( aOffset ), sizeof( value ) );
    return value;
}


/// The offsets of the directory entries of the streams of a compound file written with its directory in one run
std::vector<size_t> streamEntries( const std::vector<uint8_t>& aBytes )
{
    constexpr size_t SECTOR = 512;
    constexpr size_t ENTRY = 128;

    std::vector<size_t> entries;

    for( size_t at = ( u32At( aBytes, 48 ) + 1 ) * SECTOR; at + ENTRY <= aBytes.size(); at += ENTRY )
    {
        const uint8_t type = aBytes[at + 66];

        if( type == 0 )
            break;

        if( type == 2 )
            entries.push_back( at );
    }

    return entries;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumDamagedBoards )


// The list of layers may end on the last layer of the chain, which is then a layer like the others
BOOST_AUTO_TEST_CASE( StackupChainMayEndOnTheLastLayerOfTheList )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    // The list is read for as long as each next layer has a name, so these end it at layer 32, the bottom, and keep the
    // mechanical layers of the second list off its end
    patch( bytes, "|LAYER33NAME=", "|LAYER33NAMX=" );
    patch( bytes, "|LAYERV7_0NAME=", "|LAYERV7_0NAMX=" );

    std::unique_ptr<BOARD> board = load( bytes );

    BOOST_REQUIRE( board );
    BOOST_CHECK_EQUAL( board->GetCopperLayerCount(), 4 );
    BOOST_CHECK_EQUAL( board->GetLayerName( B_Cu ), wxString( wxS( "Signal Bottom" ) ) );
    BOOST_REQUIRE_EQUAL( board->Tracks().size(), 1 );
    BOOST_CHECK_EQUAL( board->Tracks().front()->GetLayer(), B_Cu );
}


BOOST_AUTO_TEST_CASE( StackupChainThatNamesNoSuchLayerIsAnError )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    patch( bytes, "NEXT=32|", "NEXT=99|" );

    BOOST_CHECK_THROW( load( bytes ), IO_ERROR );
}


BOOST_AUTO_TEST_CASE( StackupChainThatComesBackIsAnError )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );
    patch( bytes, "NEXT=32|", "NEXT=01|" );

    BOOST_CHECK_THROW( load( bytes ), IO_ERROR );
}


// A file cut at any point is read or refused
BOOST_AUTO_TEST_CASE( ACutFileEndsInAMessage )
{
    const std::vector<uint8_t> whole = written( *smallBoard() );

    for( size_t length = 0; length < whole.size(); length += 97 )
    {
        const std::string said = outcome( std::vector<uint8_t>( whole.begin(), whole.begin() + length ) );
        BOOST_CHECK_MESSAGE( said.empty(), "cut at " << length << ": " << said );
    }
}


// A directory entry which gives its stream a length the file cannot hold
BOOST_AUTO_TEST_CASE( AStreamOfAWrongLengthEndsInAMessage )
{
    const std::vector<uint8_t> whole = written( *smallBoard() );
    const std::vector<size_t>  entries = streamEntries( whole );

    BOOST_REQUIRE_GT( entries.size(), 10 );

    for( size_t entry : entries )
    {
        for( uint64_t size : { uint64_t( whole.size() ) * 2, uint64_t( 0x7FFFFFFF ), uint64_t( 1 ) << 62 } )
        {
            std::vector<uint8_t> bytes = whole;
            std::memcpy( &bytes[entry + 120], &size, sizeof( size ) );

            const std::string said = outcome( bytes );
            BOOST_CHECK_MESSAGE( said.empty(), "entry at " << entry << ", length " << size << ": " << said );
        }
    }
}


// Garbage above a stream's 32 bits of length in a file of 512-byte sectors, which some programs leave there, is not
// part of the length
BOOST_AUTO_TEST_CASE( TheUnusedHalfOfALengthIsIgnored )
{
    std::vector<uint8_t> bytes = written( *smallBoard() );

    for( size_t entry : streamEntries( bytes ) )
    {
        const uint32_t garbage = 0xFFFFFFFF;
        std::memcpy( &bytes[entry + 124], &garbage, sizeof( garbage ) );
    }

    std::unique_ptr<BOARD> board = load( bytes );

    BOOST_REQUIRE( board );
    BOOST_CHECK_EQUAL( board->Tracks().size(), 1 );
}


// Every length inside a stream, one at a time, made longer than what follows it
BOOST_AUTO_TEST_CASE( ARecordOfAWrongLengthEndsInAMessage )
{
    const std::vector<uint8_t> whole = written( *smallBoard() );

    for( size_t at = 512; at + 4 <= whole.size(); at += 41 )
    {
        std::vector<uint8_t> bytes = whole;
        const uint32_t       huge = 0x00FFFFF0;
        std::memcpy( &bytes[at], &huge, sizeof( huge ) );

        const std::string said = outcome( bytes );
        BOOST_CHECK_MESSAGE( said.empty(), "at " << at << ": " << said );
    }
}


// A count of corners, of holes' corners or of reference points which the record cannot hold
BOOST_AUTO_TEST_CASE( ACountOfAWrongSizeIsRefused )
{
    {
        RECORD body = region( 0 );
        body.Put<uint32_t>( 0xFFFFFFF0 ).Zeros( 32 );
        ALTIUM_BINARY_PARSER reader = framed( ALTIUM_RECORD::REGION, body ).Parser();
        BOOST_CHECK_THROW( AREGION6 element( reader, false ), IO_ERROR );
    }

    {
        RECORD body = region( 1 );
        body.Put<uint32_t>( 0 ).Put<uint32_t>( 0xFFFFFFF0 ).Zeros( 32 );
        ALTIUM_BINARY_PARSER reader = framed( ALTIUM_RECORD::REGION, body ).Parser();
        BOOST_CHECK_THROW( AREGION6 element( reader, false ), IO_ERROR );
    }

    {
        RECORD record;
        record.Zeros( 2 ).Properties( "|LAYER=MECHANICAL1|REFERENCES_COUNT=2000000000" );
        ALTIUM_BINARY_PARSER reader = record.Parser();
        BOOST_CHECK_THROW( ADIMENSION6 element( reader ), IO_ERROR );
    }
}


// An entry of the directory has to lie in the file whole, not only its first byte
BOOST_AUTO_TEST_CASE( ADirectoryEntryCutShortIsRefused )
{
    // A header, and the directory in the third sector, of which the file holds 64 bytes
    std::vector<uint8_t> cut( 3 * 512 + 64, 0 );
    const uint8_t        signature[] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };

    std::copy( std::begin( signature ), std::end( signature ), cut.begin() );
    cut[26] = 3; // major version
    cut[48] = 2; // first sector of the directory

    BOOST_CHECK_THROW( CFB::CompoundFileReader( cut.data(), cut.size() ), CFB::FileCorrupted );
}


BOOST_AUTO_TEST_SUITE_END()

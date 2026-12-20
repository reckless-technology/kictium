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
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <io/altium/altium_writer_primitives.h>

#include <cstdint>
#include <string>
#include <vector>

#include <wx/mstream.h>
#include <wx/zstream.h>

// The encodings both Altium writers share (#840). Each case states the bytes Altium's files hold, so that the shared
// copy keeps what the two writers wrote before it.

using namespace ALTIUM_WRITING;

namespace
{
std::vector<uint8_t> bytesOf( const std::string& aText )
{
    return std::vector<uint8_t>( aText.begin(), aText.end() );
}
} // namespace


BOOST_AUTO_TEST_SUITE( AltiumWriterPrimitives )


BOOST_AUTO_TEST_CASE( Latin1KeepsWhatItCanAndMarksTheRest )
{
    bool isLossless = false;
    BOOST_CHECK_EQUAL( toLatin1( wxString::FromUTF8( "R\xc3\xa9sistance" ), isLossless ), "R\xe9sistance" );
    BOOST_CHECK( isLossless );
    BOOST_CHECK( isLatin1( wxString::FromUTF8( "R\xc3\xa9sistance" ) ) );

    // A Greek omega is not in Latin-1: a question mark, and the text marked as not kept
    BOOST_CHECK_EQUAL( toLatin1( wxString::FromUTF8( "10 k\xce\xa9" ), isLossless ), "10 k?" );
    BOOST_CHECK( !isLossless );
    BOOST_CHECK( !isLatin1( wxString::FromUTF8( "10 k\xce\xa9" ) ) );
}


BOOST_AUTO_TEST_CASE( AShortStringIsCutAtTheLengthAByteCanGive )
{
    const wxString longText( wxS( 'x' ), 300 );

    BOOST_CHECK_EQUAL( toShortLatin1( longText ).size(), SHORT_STRING_LENGTH );
    BOOST_CHECK_EQUAL( toShortLatin1( wxS( "abc" ) ), "abc" );

    std::vector<uint8_t> shortString;
    appendShortString( shortString, wxS( "abc" ) );
    BOOST_CHECK( shortString == ( std::vector<uint8_t>{ 3, 'a', 'b', 'c' } ) );

    shortString.clear();
    appendShortString( shortString, longText );
    BOOST_REQUIRE_EQUAL( shortString.size(), 256u );
    BOOST_CHECK_EQUAL( shortString[0], 255 );
}


BOOST_AUTO_TEST_CASE( NumbersAreLittleEndian )
{
    std::vector<uint8_t> bytes;
    appendLittleEndian( bytes, 0x12345678, 4 );
    appendLittleEndian( bytes, 0xABCD, 2 );
    BOOST_CHECK( bytes == ( std::vector<uint8_t>{ 0x78, 0x56, 0x34, 0x12, 0xCD, 0xAB } ) );

    BYTES buffer;
    buffer.U8( 0x1FF ).U16( 0x0102 ).U32( 0x03040506 ).I32( -2 ).Zeros( 2 );
    BOOST_CHECK(
            buffer.Data()
            == ( std::vector<uint8_t>{ 0xFF, 0x02, 0x01, 0x06, 0x05, 0x04, 0x03, 0xFE, 0xFF, 0xFF, 0xFF, 0, 0 } ) );

    BYTES real;
    real.F64( 1.0 ); // 0x3FF0000000000000
    BOOST_CHECK( real.Data() == ( std::vector<uint8_t>{ 0, 0, 0, 0, 0, 0, 0xF0, 0x3F } ) );
}


BOOST_AUTO_TEST_CASE( EachBlockHasItsLengthAsTheFormatGivesIt )
{
    // A property block counts its terminating zero
    BOOST_CHECK( propertyBlock( "|A=1" ) == ( std::vector<uint8_t>{ 5, 0, 0, 0, '|', 'A', '=', '1', 0 } ) );

    // A schematic binary block: three bytes of length and a flag byte of 1
    BOOST_CHECK( binaryBlock( { 0xAA, 0xBB } ) == ( std::vector<uint8_t>{ 2, 0, 0, 1, 0xAA, 0xBB } ) );

    // A board string block: the block's length, then a short string
    BOOST_CHECK( stringBlock( wxS( "R1" ) ) == ( std::vector<uint8_t>{ 3, 0, 0, 0, 2, 'R', '1' } ) );

    // A board subrecord: four bytes of length, then the bytes
    BYTES subrecord;
    subrecord.Block( bytesOf( "xyz" ) );
    BOOST_CHECK( subrecord.Data() == ( std::vector<uint8_t>{ 3, 0, 0, 0, 'x', 'y', 'z' } ) );
}


BOOST_AUTO_TEST_CASE( ZlibCompressionComesBackWhole )
{
    const std::string text = "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION(('a model'),'2;1');\nENDSEC;\n";

    const std::vector<uint8_t> fromBytes = zlibCompress( bytesOf( text ) );
    const std::vector<uint8_t> fromChars = zlibCompress( std::vector<char>( text.begin(), text.end() ) );

    // Both writers' inputs give the same stream, with a zlib header (0x78) as Altium's model streams have
    BOOST_CHECK( fromBytes == fromChars );
    BOOST_REQUIRE_GE( fromBytes.size(), 2u );
    BOOST_CHECK_EQUAL( fromBytes[0], 0x78 );

    wxMemoryInputStream  compressed( fromBytes.data(), fromBytes.size() );
    wxZlibInputStream    zlib( compressed, wxZLIB_ZLIB );
    std::vector<uint8_t> restored( text.size() + 16 );
    zlib.Read( restored.data(), restored.size() );
    restored.resize( zlib.LastRead() );

    BOOST_CHECK( restored == bytesOf( text ) );
}


BOOST_AUTO_TEST_SUITE_END()

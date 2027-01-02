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


#include <qa_utils/file_utils.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <set>

#include <wx/ffile.h>

#include <sim/spice_name_codec.h>


BOOST_AUTO_TEST_SUITE( SpiceNameCodec )


BOOST_AUTO_TEST_CASE( NamesGoInAsciiAndComeBack )
{
    // Omega, then a letter outside the basic plane
    const std::string name = "v(/\xce\xa9_1,\xf0\x9d\x9b\x80)";
    const std::string encoded = SPICE_NAME_CODEC::Encode( name );

    BOOST_CHECK_EQUAL( encoded, "v(/__u3a9__1,__u1d6c0_)" );
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( encoded ), name );

    // ngspice's own names, and one which only looks like an encoded one, are left as they are
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( "__u31_ __u3a9 __u" ), "__u31_ __u3a9 __u" );
}


// One character of each length in UTF-8, the last two the ends of the range beyond 16 bits (#1376)
BOOST_AUTO_TEST_CASE( CharactersOfEveryLengthAreWholeCodePoints )
{
    const std::string name = "a\xc2\x80\xe2\x82\xac\xf0\x90\x80\x80\xf4\x8f\xbf\xbf";
    const std::string encoded = SPICE_NAME_CODEC::Encode( name );

    BOOST_CHECK_EQUAL( encoded, "a__u80___u20ac___u10000___u10ffff_" );
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( encoded ), name );
}


BOOST_AUTO_TEST_CASE( TextWhichIsNotUtf8IsPassedOn )
{
    // A byte which starts nothing, one cut off, a following byte missing, a longer spelling, a half of UTF-16, and a
    // code beyond the last
    for( const char* text : { "\x80", "a\xce", "\xce(", "\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80" } )
        BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Encode( text ), text );
}


BOOST_AUTO_TEST_CASE( FileNamesAndTheMicroSignAreLeftAlone )
{
    const std::string include = ".include \"\xce\xa9.lib\"";
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCircuitLine( include ), include );

    const std::string source = "source \xce\xa9.cir";
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCommand( source ), source );

    // The quoted value of a parameter is a file name; 1 micro farad is ngspice's to read
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeCircuitLine( "A1 \xce\xa9 m1 file=\"\xce\xa9.txt\" c=1\xc2\xb5" ),
                       "A1 __u3a9_ m1 file=\"\xce\xa9.txt\" c=1\xc2\xb5" );
}


BOOST_AUTO_TEST_CASE( OnlyALibraryWithSuchNamesIsCopied )
{
    KI_TEST::SCOPED_TEMP_DIR dir( wxS( "spice_names" ) );
    const wxString           folder = dir.PathStr() + wxS( "/" );
    const wxString           copies = folder + wxS( "copies" );

    auto write = [&]( const wxString& aName, const std::string& aText )
    {
        wxFFile file( folder + aName, wxS( "wb" ) );
        BOOST_REQUIRE( file.Write( aText.data(), aText.size() ) == aText.size() );
    };

    auto include = [&]( const wxString& aName )
    {
        return ".include \"" + ( folder + aName ).utf8_string() + "\"";
    };

    // Names beyond ASCII only in a comment
    write( wxS( "plain.lib" ), "* \xce\xa9\n.model d D ; \xce\xa9\n" );
    BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeInclude( include( wxS( "plain.lib" ) ), copies ),
                       include( wxS( "plain.lib" ) ) );

    // A library which reads a section of another, beside it, which has such a name
    write( wxS( "outer.lib" ), ".lib \"inner.lib\" typical\n" );
    write( wxS( "inner.lib" ), ".lib typical\n.model d\xce\xa9 D\n.endl\n" );

    const std::string line = SPICE_NAME_CODEC::EncodeInclude( include( wxS( "outer.lib" ) ), copies );
    BOOST_REQUIRE( line != include( wxS( "outer.lib" ) ) );

    auto read = []( const std::string& aLine )
    {
        const size_t     begin = aLine.find( '"' ) + 1;
        const wxFileName path( wxString::FromUTF8( aLine.substr( begin, aLine.find( '"', begin ) - begin ) ) );
        wxFFile          file( path.GetFullPath(), wxS( "rb" ) );
        std::string      text( file.Length(), '\0' );
        file.Read( text.data(), text.size() );
        return text;
    };

    const std::string outer = read( line );
    BOOST_CHECK_MESSAGE( outer.find( "typical" ) != std::string::npos, outer );
    BOOST_CHECK_EQUAL( read( outer ), ".lib typical\n.model d__u3a9_ D\n.endl\n" );
}


/// Each net name comes back as itself, no two become one, and a plain name is not touched (#1305)
BOOST_AUTO_TEST_CASE( NetNamesWithPunctuation )
{
    for( const char* plain : { "/out", "Net-_R1-Pad1_", "+5V", "/a}b", "/a/b", "/x__y", "/x__u41x", "/x__ub-1" } )
        BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeNetName( plain ), plain );

    const std::vector<std::string> names = {
        "/a{b", "/a;b", "/a=b", "/a'b", "/a\"b", "/a//b", "/a///b", "/x;y", "/x__u3b_y", "/x__U3B_y", "___u3b_",
        "__u5f__u3b_", "/p\xc3\xa9", "/p__ue9_", "/a__u2f_", "/x__u41_",
        // An escape which only comes about once the character after it is written as a sequence
        "__u7b{", "{_u7b_", "__u7b\xc3\xa9", "\xc3\xa9_u7b_", "/w__u7b"
    };
    std::set<std::string> encoded;

    for( const std::string& name : names )
    {
        BOOST_TEST_CONTEXT( name )
        {
            const std::string vector = SPICE_NAME_CODEC::EncodeVectorName( name );

            BOOST_CHECK_EQUAL( vector.find_first_of( "{;='\"" ), std::string::npos );
            BOOST_CHECK_EQUAL( vector.find( "//" ), std::string::npos );
            BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::Decode( vector ), name );

            // ngspice lower-cases names
            std::string lower = vector;
            std::transform( lower.begin(), lower.end(), lower.begin(), ::tolower );
            encoded.insert( lower );
        }
    }

    for( const std::string& name : names )
    {
        BOOST_CHECK_EQUAL( SPICE_NAME_CODEC::EncodeVectorName( "V(" + name + ")" ),
                           "V(" + SPICE_NAME_CODEC::EncodeVectorName( name ) + ")" );
    }

    const std::vector<std::string> pieces = { "_", "u", "7b", "{", "/", "\xc3\xa9", "x" };
    std::vector<std::string>       longest = { "" };
    int                            failures = 0;

    for( int length = 1; length <= 6; ++length )
    {
        std::vector<std::string> next;

        for( const std::string& start : longest )
        {
            for( const std::string& piece : pieces )
            {
                next.push_back( start + piece );

                if( SPICE_NAME_CODEC::Decode( SPICE_NAME_CODEC::EncodeVectorName( next.back() ) ) != next.back() )
                    ++failures;
            }
        }

        longest = std::move( next );
    }

    BOOST_CHECK_EQUAL( failures, 0 );

    // "/x__u3b_y" and "/x__U3B_y" are one node to ngspice before and after
    BOOST_CHECK_EQUAL( encoded.size(), names.size() - 1 );
}

/// No two nets are one to ngspice, which ignores case, and each comes back as itself (#1325)
BOOST_AUTO_TEST_CASE( NetNamesWhichDifferOnlyInCase )
{
    // Names which no other meets are as they are alone, and the names of ground are one net
    for( const auto& [name, spiceName] :
         SPICE_NAME_CODEC::NetNames( { "/Out", "/a;B", "gnd", "GND", "Net-_R1-Pad1_" } ) )
        BOOST_CHECK_EQUAL( spiceName, SPICE_NAME_CODEC::EncodeNetName( name ) );

    // All names of some pieces, among them what an encoded capital reads as
    const std::vector<std::string> pieces = { "a", "A", "_", "u", "41", "{", "__u41_" };
    std::set<std::string>          names = { "" };

    for( int length = 1; length <= 4; ++length )
    {
        const std::set<std::string> shorter = names;

        for( const std::string& start : shorter )
        {
            for( const std::string& piece : pieces )
                names.insert( start + piece );
        }
    }

    names.erase( "" );

    std::set<std::string> nodes;
    int                   failures = 0;

    for( const auto& [name, spiceName] : SPICE_NAME_CODEC::NetNames( names ) )
    {
        const std::string node = SPICE_NAME_CODEC::FoldCase( spiceName );

        nodes.insert( node );

        // ngspice gives back what it holds, and a name written as it would be alone comes back in lower case
        if( SPICE_NAME_CODEC::FoldCase( SPICE_NAME_CODEC::Decode( node ) ) != SPICE_NAME_CODEC::FoldCase( name )
            || ( spiceName != SPICE_NAME_CODEC::EncodeNetName( name ) && SPICE_NAME_CODEC::Decode( node ) != name ) )
        {
            ++failures;
        }
    }

    BOOST_CHECK_EQUAL( failures, 0 );
    BOOST_CHECK_EQUAL( nodes.size(), names.size() );
}


BOOST_AUTO_TEST_SUITE_END()

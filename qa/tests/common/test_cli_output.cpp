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

#include <cli_output.h>

#include <clocale>
#include <cstdio>
#include <string>

#include <wx/filefn.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/wxcrt.h>

// The command-line program's writes and wx's log target share a stream, and neither loses the other's text (#978). A
// C stream takes the orientation of its first write; glibc then refuses writes of the other kind, so on Linux these
// cases fail if CliWrite() goes back to a wide write. macOS's C library does not enforce orientation, so there they
// pass either way. Each case writes to a temporary file, not to stderr, which the test runner reports on; on Windows
// the file is opened in text mode, as stderr is there, so that a wide write is converted to the code page as it is on
// stderr (in a binary stream the C library writes it as UTF-16).

namespace
{
/// A temporary stream, read back whole
class STREAM
{
public:
    STREAM()
    {
#ifdef __WINDOWS__
        // tmpfile() opens a binary stream; stderr is a text one
        m_path = wxFileName::CreateTempFileName( wxS( "cli_output" ) );
        BOOST_REQUIRE( !m_path.IsEmpty() );
        m_file = wxFopen( m_path, wxS( "w+" ) );
#else
        m_file = std::tmpfile();
#endif
        BOOST_REQUIRE( m_file );
    }

    ~STREAM()
    {
        std::fclose( m_file );

        if( !m_path.IsEmpty() )
            wxRemoveFile( m_path );
    }

    FILE* File() const { return m_file; }

    /// What was written to the stream, as bytes
    std::string Bytes() const
    {
        std::fflush( m_file );
        std::rewind( m_file );

        std::string bytes;
        char        buffer[256];
        size_t      count = 0;

        while( ( count = std::fread( buffer, 1, sizeof( buffer ), m_file ) ) > 0 )
            bytes.append( buffer, count );

        return bytes;
    }

private:
    FILE*    m_file = nullptr;
    wxString m_path; ///< the file's name, where it has one
};


/// A line as wx's log target writes it to \a aStream: as bytes
void logLine( FILE* aStream, const wxString& aText )
{
    wxLogStderr target( aStream );

    target.LogText( aText );
}


/// The C library's character type locale set to "C" while it lives, as for a program started with LANG unset
class C_CHARACTER_LOCALE
{
public:
    C_CHARACTER_LOCALE() :
            m_saved( std::setlocale( LC_CTYPE, nullptr ) )
    {
        std::setlocale( LC_CTYPE, "C" );
    }

    ~C_CHARACTER_LOCALE() { std::setlocale( LC_CTYPE, m_saved.c_str() ); }

private:
    std::string m_saved;
};


bool contains( const std::string& aBytes, const std::string& aText )
{
    return aBytes.find( aText ) != std::string::npos;
}


/// \a aBytes with every byte that is not printable ASCII written as \xNN, so that a failure shows what the stream
/// holds
std::string printable( const std::string& aBytes )
{
    static const char digits[] = "0123456789ABCDEF";
    std::string       text;

    for( char character : aBytes )
    {
        const unsigned char byte = static_cast<unsigned char>( character );

        if( byte >= 0x20 && byte < 0x7F && byte != '\\' )
        {
            text += character;
        }
        else
        {
            text += "\\x";
            text += digits[byte >> 4];
            text += digits[byte & 0x0F];
        }
    }

    return text;
}
} // namespace


BOOST_AUTO_TEST_SUITE( CliOutput )


BOOST_AUTO_TEST_CASE( AWarningAfterALoggedErrorIsKept )
{
    STREAM stream;

    logLine( stream.File(), wxS( "schema file not found" ) );
    BOOST_CHECK_GE( CliPrintf( stream.File(), wxS( "Warning: %d not kept: %s\n" ), 2, wxS( "zone corner style" ) ), 0 );

    std::string bytes = stream.Bytes();

    BOOST_CHECK_MESSAGE( contains( bytes, "schema file not found" ), printable( bytes ) );
    BOOST_CHECK_MESSAGE( contains( bytes, "Warning: 2 not kept: zone corner style\n" ), printable( bytes ) );
}


BOOST_AUTO_TEST_CASE( ALoggedErrorAfterAWarningIsKept )
{
    STREAM stream;

    CliWrite( stream.File(), wxS( "Warning: 1 not kept: net class differential pair width or gap\n" ) );
    logLine( stream.File(), wxS( "library failed to load" ) );
    CliPrintf( stream.File(), wxS( "%s\n" ), wxS( "Done" ) );

    std::string bytes = stream.Bytes();

    BOOST_CHECK_MESSAGE( contains( bytes, "Warning: 1 not kept: net class differential pair width or gap\n" ),
                         printable( bytes ) );
    BOOST_CHECK_MESSAGE( contains( bytes, "library failed to load" ), printable( bytes ) );
    BOOST_CHECK_MESSAGE( contains( bytes, "Done\n" ), printable( bytes ) );
}


BOOST_AUTO_TEST_CASE( ATranslatedMessageKeepsItsAccentedLetters )
{
    STREAM stream;

    // "R", e acute, "sum", e acute: UTF-8 escapes, so the source stays ASCII
    wxString word = wxString::FromUTF8( "R\xC3\xA9sum\xC3\xA9" );

    {
        // Under the C locale, where a conversion through the locale loses the accents: the bytes are UTF-8 whatever the
        // locale is
        C_CHARACTER_LOCALE locale;

        logLine( stream.File(), wxS( "a logged line first" ) );
        CliPrintf( stream.File(), wxS( "%s\n" ), word );
    }

    std::string bytes = stream.Bytes();

#ifdef __WINDOWS__
    // A wide write there, through the C library's locale: the line is kept, and its accented bytes are the locale's
    BOOST_CHECK_MESSAGE( contains( bytes, "sum" ), printable( bytes ) );
#else
    BOOST_CHECK_MESSAGE( contains( bytes, "R\xC3\xA9sum\xC3\xA9\n" ), printable( bytes ) );
#endif
}


BOOST_AUTO_TEST_SUITE_END()

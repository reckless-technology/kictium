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


#include "spice_name_codec.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <string_view>
#include <vector>

#include <wx/crt.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/log.h>

namespace
{

const std::string_view PREFIX = "__u";

bool isAscii( const std::string& aText )
{
    return std::all_of( aText.begin(), aText.end(),
                        []( unsigned char aByte )
                        {
                            return aByte < 128;
                        } );
}


std::string firstWord( const std::string& aLine )
{
    std::string word;
    size_t      pos = aLine.find_first_not_of( " \t" );

    for( ; pos != std::string::npos && pos < aLine.size() && !isspace( (unsigned char) aLine[pos] ); ++pos )
        word += (char) tolower( (unsigned char) aLine[pos] );

    return word;
}


bool takesFileName( const std::string& aWord )
{
    for( const char* word :
         { ".include", ".inc", ".lib", "cd", "codemodel", "load", "set", "shell", "source", "wrdata", "write" } )
    {
        if( aWord == word )
            return true;
    }

    return false;
}


/// The characters of a net name which ngspice reads as its own
bool isPunctuation( uint32_t aCode )
{
    return aCode == '{' || aCode == ';' || aCode == '=' || aCode == '\'' || aCode == '"';
}


bool isCapital( uint32_t aCode )
{
    return aCode >= 'A' && aCode <= 'Z';
}


// Code points are read from and written to UTF-8 here, not through a wxString: on Windows a wxString's character is 16
// bits, and one beyond that went to ngspice as its two UTF-16 halves (#1376)

void appendUtf8( std::string& aText, uint32_t aCode )
{
    if( aCode < 0x80 )
    {
        aText += static_cast<char>( aCode );
        return;
    }

    const int following = aCode < 0x800 ? 1 : aCode < 0x10000 ? 2 : 3;

    aText += static_cast<char>( ( 0xFF80 >> following ) | ( aCode >> ( 6 * following ) ) );

    for( int ii = following - 1; ii >= 0; --ii )
        aText += static_cast<char>( 0x80 | ( ( aCode >> ( 6 * ii ) ) & 0x3F ) );
}


/// The character of UTF-8 text which starts at @p aPos, which moves past it; false where the text is not UTF-8
bool readUtf8( const std::string& aText, size_t& aPos, uint32_t& aCode )
{
    const unsigned char lead = aText[aPos];
    const int           following = lead < 0x80               ? 0
                                    : ( lead & 0xE0 ) == 0xC0 ? 1
                                    : ( lead & 0xF0 ) == 0xE0 ? 2
                                    : ( lead & 0xF8 ) == 0xF0 ? 3
                                                              : -1;

    if( following < 0 || aText.size() - aPos <= static_cast<size_t>( following ) )
        return false;

    uint32_t code = following ? lead & ( 0x3F >> following ) : lead;

    for( int ii = 1; ii <= following; ++ii )
    {
        const unsigned char next = aText[aPos + ii];

        if( ( next & 0xC0 ) != 0x80 )
            return false;

        code = ( code << 6 ) | ( next & 0x3F );
    }

    // A character has one spelling, the shortest, and the halves of UTF-16 are not characters
    const uint32_t least = following == 0 ? 0 : following == 1 ? 0x80 : following == 2 ? 0x800 : 0x10000;

    if( code < least || code > 0x10FFFF || ( code >= 0xD800 && code <= 0xDFFF ) )
        return false;

    aPos += following + 1;
    aCode = code;
    return true;
}


/// Whether a sequence which Decode() reads starts at @p aPos, and if so its character and one past its end
bool readSequence( const std::string& aText, size_t aPos, uint32_t& aCode, size_t& aEnd )
{
    if( aText.size() - aPos < PREFIX.size()
        || !std::equal(
                PREFIX.begin(), PREFIX.end(), aText.begin() + aPos,
                []( char aExpected, char aActual )
                {
                    return aExpected == tolower( (unsigned char) aActual );
                } ) )
    {
        return false;
    }

    size_t   end = aPos + PREFIX.size();
    uint32_t code = 0;

    while( end < aText.size() && isxdigit( (unsigned char) aText[end] ) && code <= 0x10FFFF )
    {
        const int digit = tolower( (unsigned char) aText[end++] );
        code = code * 16 + ( digit <= '9' ? digit - '0' : digit - 'a' + 10 );
    }

    // Only what the encoders write: a name holding "__u41_" of its own keeps it
    const bool isWritten = ( code >= 128 && code <= 0x10FFFF ) || isPunctuation( code ) || isCapital( code )
                           || code == '/' || code == '_';

    if( !isWritten || end >= aText.size() || aText[end] != '_' )
        return false;

    aCode = code;
    aEnd = end + 1;
    return true;
}


/**
 * Whether the underscore at @p aPos of a name must itself be written as a sequence: it starts "__u" and hexadecimal
 * digits which end there as a sequence would, or would once what follows them is written.  ")" and "," end a net's name
 * within the name of a vector.
 */
bool needsEscape( const std::string& aName, size_t aPos, bool aEncodeCapitals )
{
    if( aName.size() - aPos < PREFIX.size() || aName[aPos + 1] != '_'
        || tolower( (unsigned char) aName[aPos + 2] ) != 'u' )
        return false;

    size_t end = aPos + PREFIX.size();

    while( end < aName.size() && isxdigit( (unsigned char) aName[end] )
           && !( aEncodeCapitals && isCapital( aName[end] ) ) )
    {
        ++end;
    }

    if( end == aName.size() )
        return end > aPos + PREFIX.size();

    const unsigned char next = aName[end];

    // A capital which is to be encoded starts with "_" itself
    if( aEncodeCapitals && isCapital( next ) )
        return true;

    if( end == aPos + PREFIX.size() )
        return false;

    return next == '_' || next == ')' || next == ',' || next >= 128 || isPunctuation( next );
}


/**
 * Encode each character above 127, except in quoted values of parameters, as file="..." is, when @p aKeepQuotedValues.
 */
std::string encode( const std::string& aText, bool aKeepQuotedValues )
{
    if( isAscii( aText ) )
        return aText;

    std::string result;
    uint32_t    previous = ' ';
    uint32_t    last = ' '; // the last character which is not a space
    bool        isInValue = false;

    for( size_t pos = 0; pos < aText.size(); )
    {
        uint32_t code = 0;

        // Text which is not UTF-8 is passed on as it is, for ngspice to report
        if( !readUtf8( aText, pos, code ) )
            return aText;

        if( aKeepQuotedValues && code == '"' && ( isInValue || last == '=' ) )
            isInValue = !isInValue;

        // ngspice itself reads the micro sign after a number as the multiplier "u"
        const bool isMicro = code == 0xB5 && ( ( previous >= '0' && previous <= '9' ) || previous == '.' );

        if( code < 128 || isInValue || isMicro )
            appendUtf8( result, code );
        else
            result += wxString::Format( wxS( "__u%x_" ), code ).utf8_string();

        previous = code;

        if( code != ' ' && code != '\t' )
            last = code;
    }

    return result;
}


/// An ".include" line, or a ".lib" line which reads a section of a file
struct INCLUDE_LINE
{
    size_t      begin = 0; ///< where the path starts, its quote included
    size_t      end = 0;   ///< one past where it ends
    std::string path;
};


bool parseInclude( const std::string& aLine, INCLUDE_LINE& aInclude )
{
    const std::string word = firstWord( aLine );
    const bool        isLib = word == ".lib";

    if( !isLib && word != ".include" && word != ".inc" )
        return false;

    const size_t begin = aLine.find_first_not_of( " \t", aLine.find_first_not_of( " \t" ) + word.size() );

    if( begin == std::string::npos )
        return false;

    const char quote = aLine[begin];
    size_t     end = 0;

    if( quote == '"' || quote == '\'' )
    {
        end = aLine.find( quote, begin + 1 );

        if( end == std::string::npos )
            return false;

        aInclude.path = aLine.substr( begin + 1, end - begin - 1 );
        ++end;
    }
    else
    {
        // A library's path ends at the section name; an included one is the rest of the line, less a comment
        end = isLib ? aLine.find_first_of( " \t", begin ) : std::min( aLine.find( ';' ), aLine.find( " $" ) );
        end = std::min( end, aLine.size() );
        end = aLine.find_last_not_of( " \t\r", end - 1 ) + 1;
        aInclude.path = aLine.substr( begin, end - begin );
    }

    // ".lib name" alone starts a section: it names no file
    if( isLib && aLine.find_first_not_of( " \t\r", end ) == std::string::npos )
        return false;

    aInclude.begin = begin;
    aInclude.end = end;
    return true;
}


/// The file an include names, as ngspice finds it: relative to the folder of the file which names it
wxString includedFile( const std::string& aPath, const wxString& aFolder )
{
    wxFileName file( wxString::FromUTF8( aPath ) );

    if( !file.IsAbsolute() )
        file.MakeAbsolute( aFolder );

    return file.FileExists() ? file.GetFullPath() : wxString();
}


struct LIBRARY_FILE
{
    std::vector<std::string> lines; ///< in UTF-8
    wxString                 folder;
    bool                     needsCopy = false;
};


/// Read @p aPath and every file it includes
void readLibraries( const wxString& aPath, std::map<wxString, LIBRARY_FILE>& aFiles )
{
    if( aFiles.count( aPath ) )
        return;

    LIBRARY_FILE& library = aFiles[aPath];
    wxFFile       file( aPath, wxS( "rb" ) );

    if( !file.IsOpened() || file.Length() <= 0 )
        return;

    std::string bytes( file.Length(), '\0' );
    bytes.resize( file.Read( bytes.data(), bytes.size() ) );

    // A library which is not UTF-8 is read as Latin-1
    if( wxString::FromUTF8( bytes ).IsEmpty() )
        bytes = wxString( bytes.data(), wxConvISO8859_1, bytes.size() ).utf8_string();

    library.folder = wxFileName( aPath ).GetPath();

    for( size_t start = 0; start < bytes.size(); )
    {
        const size_t end = std::min( bytes.find( '\n', start ), bytes.size() );
        std::string  line = bytes.substr( start, end - start );
        start = end + 1;

        INCLUDE_LINE include;

        if( parseInclude( line, include ) )
        {
            if( const wxString child = includedFile( include.path, library.folder ); !child.IsEmpty() )
                readLibraries( child, aFiles );
        }
        else if( line.find_first_not_of( " \t" ) != std::string::npos && line[line.find_first_not_of( " \t" )] != '*' )
        {
            // Comments are nothing to ngspice
            const std::string code = line.substr( 0, std::min( line.find( ';' ), line.find( " $" ) ) );

            if( SPICE_NAME_CODEC::EncodeCircuitLine( code ) != code )
                library.needsCopy = true;
        }

        library.lines.push_back( std::move( line ) );
    }
}


wxString copyName( const wxString& aPath, const wxString& aCopyDir )
{
    const wxFileName source( aPath );
    wxFileName       copy( aCopyDir, wxEmptyString );

    // Files of one name in different folders get different copies
    copy.SetName( source.GetName()
                  + wxString::Format( wxS( "-%zx" ), std::hash<std::string>()( aPath.utf8_string() ) ) );
    copy.SetExt( source.GetExt() );

    return copy.GetFullPath();
}

} // namespace


std::string SPICE_NAME_CODEC::Encode( const std::string& aText )
{
    return encode( aText, false );
}


std::string SPICE_NAME_CODEC::Decode( const std::string& aText )
{
    std::string result;
    size_t      done = 0;

    // ngspice lower-cases names, so either case of the prefix is read
    for( size_t pos = aText.find( '_' ); pos != std::string::npos; pos = aText.find( '_', pos ) )
    {
        uint32_t code = 0;
        size_t   end = 0;

        if( readSequence( aText, pos, code, end ) )
        {
            result.append( aText, done, pos - done );
            appendUtf8( result, code );
            done = end;
            pos = end;
        }
        else
        {
            ++pos;
        }
    }

    result.append( aText, done );
    return result;
}


std::string SPICE_NAME_CODEC::EncodeNetName( const std::string& aName, bool aEncodeCapitals )
{
    std::string result;

    for( size_t ii = 0; ii < aName.size(); ++ii )
    {
        const unsigned char ch = aName[ii];

        // "//" starts a comment
        const bool isSecondSlash = ch == '/' && ii > 0 && aName[ii - 1] == '/';

        if( isPunctuation( ch ) || isSecondSlash || ( aEncodeCapitals && isCapital( ch ) )
            || ( ch == '_' && needsEscape( aName, ii, aEncodeCapitals ) ) )
            result += wxString::Format( wxS( "__u%x_" ), ch ).utf8_string();
        else
            result += aName[ii];
    }

    return result;
}


std::string SPICE_NAME_CODEC::FoldCase( const std::string& aName )
{
    std::string result = aName;

    for( char& ch : result )
    {
        if( isCapital( (unsigned char) ch ) )
            ch += 'a' - 'A';
    }

    return result;
}


std::map<std::string, std::string> SPICE_NAME_CODEC::NetNames( const std::set<std::string>& aNames )
{
    // The names which are one to ngspice, each group in byte order
    std::map<std::string, std::vector<std::string>> groups;

    for( const std::string& name : aNames )
        groups[FoldCase( EncodeNetName( name ) )].push_back( name );

    std::map<std::string, std::string> result;

    for( const auto& [key, names] : groups )
    {
        const bool isGround = key == "gnd" || key == "0";

        for( const std::string& name : names )
            result[name] = EncodeNetName( name, !isGround && name != names.back() );
    }

    return result;
}


std::string SPICE_NAME_CODEC::EncodeVectorName( const std::string&                        aName,
                                                const std::map<std::string, std::string>& aNetNames )
{
    std::string result;

    // A net's name holds none of these, which part it from the rest of a vector's name
    for( size_t start = 0; start <= aName.size(); )
    {
        const size_t      end = std::min( aName.find_first_of( "(),", start ), aName.size() );
        const std::string part = aName.substr( start, end - start );
        const auto        it = aNetNames.find( part );

        result += it != aNetNames.end() ? it->second : EncodeNetName( part );

        if( end < aName.size() )
            result += aName[end];

        start = end + 1;
    }

    return Encode( result );
}


void SPICE_NAME_CODEC::CapitalNames( const std::string& aLine, std::map<std::string, std::string>& aNetNames )
{
    const std::string_view delimiters = " \t\r()[],={}'";

    for( size_t start = aLine.find_first_not_of( delimiters ); start != std::string::npos; )
    {
        const size_t      end = std::min( aLine.find_first_of( delimiters, start ), aLine.size() );
        const std::string word = aLine.substr( start, end - start );
        const std::string name = Decode( word );

        if( name != word && EncodeNetName( name, true ) == word && EncodeNetName( name ) != word )
            aNetNames[name] = word;

        start = aLine.find_first_not_of( delimiters, end );
    }
}


std::string SPICE_NAME_CODEC::EncodeCircuitLine( const std::string& aLine )
{
    return takesFileName( firstWord( aLine ) ) ? aLine : encode( aLine, true );
}


std::string SPICE_NAME_CODEC::EncodeInclude( const std::string& aLine, const wxString& aCopyDir )
{
    INCLUDE_LINE include;

    if( !parseInclude( aLine, include ) )
        return aLine;

    const wxString root = includedFile( include.path, wxFileName::GetCwd() );

    if( root.IsEmpty() )
        return aLine;

    std::map<wxString, LIBRARY_FILE> files;
    readLibraries( root, files );

    // A file which includes one to be copied is copied too, to name the copy
    for( bool hasChanged = true; hasChanged; )
    {
        hasChanged = false;

        for( auto& [path, library] : files )
        {
            for( const std::string& line : library.lines )
            {
                INCLUDE_LINE child;

                if( library.needsCopy || !parseInclude( line, child ) )
                    continue;

                const auto it = files.find( includedFile( child.path, library.folder ) );

                if( it != files.end() && it->second.needsCopy )
                    library.needsCopy = hasChanged = true;
            }
        }
    }

    if( !files[root].needsCopy )
        return aLine;

    auto renamed = []( const std::string& aText, const INCLUDE_LINE& aInclude, const wxString& aPath )
    {
        return aText.substr( 0, aInclude.begin ) + "\"" + aPath.utf8_string() + "\"" + aText.substr( aInclude.end );
    };

    wxFileName::Mkdir( aCopyDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL );

    for( const auto& [path, library] : files )
    {
        if( !library.needsCopy )
            continue;

        std::string text;

        for( const std::string& line : library.lines )
        {
            INCLUDE_LINE child;

            if( parseInclude( line, child ) )
            {
                const wxString childPath = includedFile( child.path, library.folder );

                if( !childPath.IsEmpty() )
                {
                    const bool isCopied = files[childPath].needsCopy;
                    text += renamed( line, child, isCopied ? copyName( childPath, aCopyDir ) : childPath ) + "\n";
                    continue;
                }
            }

            text += EncodeCircuitLine( line ) + "\n";
        }

        wxFFile copy( copyName( path, aCopyDir ), wxS( "wb" ) );

        if( !copy.IsOpened() || copy.Write( text.data(), text.size() ) != text.size() )
        {
            wxLogError( wxS( "Could not write '%s'" ), copyName( path, aCopyDir ) );
            return aLine;
        }
    }

    return renamed( aLine, include, copyName( root, aCopyDir ) );
}


std::string SPICE_NAME_CODEC::EncodeCommand( const std::string& aCommand )
{
    return takesFileName( firstWord( aCommand ) ) ? aCommand : encode( aCommand, false );
}

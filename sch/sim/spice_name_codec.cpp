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
#include <string_view>

#include <wx/string.h>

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


/**
 * Encode each character above 127, except in quoted values of parameters, as file="..." is, when @p aKeepQuotedValues.
 */
std::string encode( const std::string& aText, bool aKeepQuotedValues )
{
    if( isAscii( aText ) )
        return aText;

    const wxString text = wxString::FromUTF8( aText );

    // Text which is not UTF-8 is passed on as it is, for ngspice to report
    if( text.IsEmpty() )
        return aText;

    wxString  result;
    wxUniChar previous = ' ';
    wxUniChar last = ' '; // the last character which is not a space
    bool      isInValue = false;

    for( wxUniChar ch : text )
    {
        const uint32_t code = ch.GetValue();

        if( aKeepQuotedValues && ch == '"' && ( isInValue || last == '=' ) )
            isInValue = !isInValue;

        // ngspice itself reads the micro sign after a number as the multiplier "u"
        const bool isMicro = code == 0xB5 && ( wxIsdigit( previous ) || previous == '.' );

        if( code < 128 || isInValue || isMicro )
            result += ch;
        else
            result += wxString::Format( wxS( "__u%x_" ), code );

        previous = ch;

        if( ch != ' ' && ch != '\t' )
            last = ch;
    }

    return result.utf8_string();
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
    size_t      pos = aText.find( PREFIX );

    while( pos != std::string::npos )
    {
        size_t   end = pos + PREFIX.size();
        uint32_t code = 0;

        while( end < aText.size() && isxdigit( (unsigned char) aText[end] ) && code <= 0x10FFFF )
        {
            const int digit = tolower( (unsigned char) aText[end++] );
            code = code * 16 + ( digit <= '9' ? digit - '0' : digit - 'a' + 10 );
        }

        // Only what Encode() writes: a name holding "__u41_" of its own keeps it
        if( code >= 128 && code <= 0x10FFFF && end < aText.size() && aText[end] == '_' )
        {
            result.append( aText, done, pos - done );
            result += wxString( wxUniChar( code ) ).utf8_string();
            done = end + 1;
            pos = aText.find( PREFIX, done );
        }
        else
        {
            pos = aText.find( PREFIX, pos + 1 );
        }
    }

    result.append( aText, done );
    return result;
}


std::string SPICE_NAME_CODEC::EncodeCircuitLine( const std::string& aLine )
{
    return takesFileName( firstWord( aLine ) ) ? aLine : encode( aLine, true );
}


std::string SPICE_NAME_CODEC::EncodeCommand( const std::string& aCommand )
{
    return takesFileName( firstWord( aCommand ) ) ? aCommand : encode( aCommand, false );
}

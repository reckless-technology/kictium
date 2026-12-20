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

#include "drc_rules_parse.h"

#include <drc/drc_rule.h>
#include <drc/drc_rule_parser.h>
#include <ki_exception.h>

#include <wx/crt.h>


namespace
{
/// Whether the character at aPosition is the first of its line that is not whitespace, and a '#'
bool isCommentStart( const wxString& aText, size_t aPosition )
{
    if( aText[aPosition] != '#' )
        return false;

    for( size_t index = aPosition; index > 0; --index )
    {
        wxUniChar previous = aText[index - 1];

        if( previous == '\n' )
            return true;

        if( !wxIsspace( previous ) )
            return false;
    }

    return true;
}


/// The first position at or after aFrom that is neither whitespace nor in a comment line, or npos
size_t skipSpaceAndComments( const wxString& aText, size_t aFrom )
{
    size_t position = aFrom;

    while( position < aText.length() )
    {
        if( isCommentStart( aText, position ) )
            position = aText.find( '\n', position );
        else if( wxIsspace( aText[position] ) )
            position++;
        else
            return position;
    }

    return wxString::npos;
}
} // namespace


bool HasDrcRulesVersionLine( const wxString& aText )
{
    size_t open = skipSpaceAndComments( aText, 0 );

    if( open == wxString::npos || aText[open] != '(' )
        return false;

    size_t         keyword = skipSpaceAndComments( aText, open + 1 );
    const wxString version = wxS( "version" );

    if( keyword == wxString::npos || aText.compare( keyword, version.length(), version ) != 0 )
        return false;

    // The keyword ends there: (versioned is not (version
    size_t after = keyword + version.length();
    return after >= aText.length() || wxIsspace( aText[after] ) || aText[after] == ')';
}


DRC_RULES_PARSE_RESULT ParseDrcRulesText( const wxString& aText, const wxString& aSource )
{
    DRC_RULES_PARSE_RESULT result;

    try
    {
        DRC_RULES_PARSER parser( HasDrcRulesVersionLine( aText ) ? aText : DRC_RULES_VERSION_LINE + aText, aSource );
        parser.Parse( result.rules, nullptr );
    }
    catch( const IO_ERROR& error )
    {
        // A PARSE_ERROR is an IO_ERROR whose problem carries the line and column
        result.rules.clear();
        result.isParsed = false;
        result.problem = error.Problem();
    }

    return result;
}

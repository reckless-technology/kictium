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

#include "drc_polygon_connect.h"

#include <regex>
#include <vector>

#include <base_units.h>
#include <eda_units.h>
#include <math/util.h>
#include <wx/intl.h>

const wxChar* const DRC_POLYGON_CONNECT::STYLE_RELIEF = wxT( "thermal_reliefs" );
const wxChar* const DRC_POLYGON_CONNECT::STYLE_SOLID = wxT( "solid" );
const wxChar* const DRC_POLYGON_CONNECT::STYLE_NONE = wxT( "none" );


namespace
{

const wxChar* const NAME_STYLE = wxT( "zone_connection" );
const wxChar* const NAME_GAP = wxT( "thermal_relief_gap" );
const wxChar* const NAME_WIDTH = wxT( "thermal_spoke_width" );
const wxChar* const NAME_SPOKES = wxT( "min_resolved_spokes" );


/// One `(constraint name ...)` clause of a rule body
struct CLAUSE
{
    wxString m_name;
    size_t   m_start = 0; ///< Offset of the opening parenthesis
    size_t   m_end = 0;   ///< Offset just after the closing one
};


bool isSpace( wxUniChar aChar )
{
    return aChar == ' ' || aChar == '\t' || aChar == '\n' || aChar == '\r';
}


/// Every constraint clause of the body, found by balancing parentheses and skipping quotes and comments
std::vector<CLAUSE> findClauses( const wxString& aBody )
{
    std::vector<CLAUSE> clauses;
    size_t              length = aBody.length();
    int                 depth = 0;
    bool                isQuoted = false;
    size_t              clauseStart = wxString::npos;

    for( size_t i = 0; i < length; ++i )
    {
        wxUniChar c = aBody[i];

        if( isQuoted )
        {
            if( c == '\\' )
                ++i;
            else if( c == '"' )
                isQuoted = false;

            continue;
        }

        if( c == '"' )
        {
            isQuoted = true;
        }
        else if( c == '#' )
        {
            while( i < length && aBody[i] != '\n' )
                ++i;
        }
        else if( c == '(' )
        {
            if( depth == 0 )
            {
                size_t next = i + 1;

                while( next < length && isSpace( aBody[next] ) )
                    ++next;

                if( aBody.Mid( next, 10 ) == wxS( "constraint" ) && next + 10 < length && isSpace( aBody[next + 10] ) )
                    clauseStart = i;
            }

            ++depth;
        }
        else if( c == ')' )
        {
            --depth;

            if( depth == 0 && clauseStart != wxString::npos )
            {
                CLAUSE clause;

                clause.m_start = clauseStart;
                clause.m_end = i + 1;

                wxString inner = aBody.Mid( clauseStart + 1, i - clauseStart - 1 );

                inner.Trim( false );
                inner = inner.Mid( 10 );
                inner.Trim( false );

                size_t nameEnd = 0;

                while( nameEnd < inner.length() && !isSpace( inner[nameEnd] ) && inner[nameEnd] != '(' )
                    ++nameEnd;

                clause.m_name = inner.Left( nameEnd );
                clauses.push_back( clause );
                clauseStart = wxString::npos;
            }
        }
    }

    return clauses;
}


const CLAUSE* find( const std::vector<CLAUSE>& aClauses, const wxChar* aName )
{
    for( const CLAUSE& clause : aClauses )
    {
        if( clause.m_name == aName )
            return &clause;
    }

    return nullptr;
}


bool isOwned( const wxString& aName )
{
    return aName == NAME_STYLE || aName == NAME_GAP || aName == NAME_WIDTH || aName == NAME_SPOKES;
}


/// The words after the constraint's name: `thermal_reliefs`, or `(min 0.5mm)`
wxString argumentsOf( const wxString& aBody, const CLAUSE& aClause )
{
    wxString inner = aBody.Mid( aClause.m_start + 1, aClause.m_end - aClause.m_start - 2 );

    inner.Trim( false );
    inner = inner.Mid( 10 );
    inner.Trim( false );
    inner = inner.Mid( aClause.m_name.length() );
    inner.Trim( false ).Trim( true );
    return inner;
}


/// The value of the first of min, opt and max that the arguments give, and the word that gave it
std::optional<wxString> boundOf( const wxString& aArguments, wxString* aWord )
{
    static const std::wregex bound( L"\\(\\s*(min|opt|max)\\s+([^)\\s]+)\\s*\\)" );

    std::wstring text = aArguments.ToStdWstring();
    std::wsmatch found;
    wxString     best;
    wxString     bestWord;
    int          rank = 4;

    for( auto it = std::wsregex_iterator( text.begin(), text.end(), bound ); it != std::wsregex_iterator(); ++it )
    {
        wxString word( ( *it )[1].str() );
        int      thisRank = word == wxS( "min" ) ? 1 : ( word == wxS( "opt" ) ? 2 : 3 );

        if( thisRank < rank )
        {
            rank = thisRank;
            best = wxString( ( *it )[2].str() );
            bestWord = word;
        }
    }

    if( rank == 4 )
        return std::nullopt;

    if( aWord )
        *aWord = bestWord;

    return best;
}


std::optional<int> lengthOf( const wxString& aArguments, wxString* aWord )
{
    std::optional<wxString> text = boundOf( aArguments, aWord );

    if( !text )
        return std::nullopt;

    return KiROUND( EDA_UNIT_UTILS::UI::DoubleValueFromString( pcbIUScale, EDA_UNITS::MM, *text ) );
}


wxString millimeters( int aValue )
{
    wxString text = EDA_UNIT_UTILS::UI::StringFromValue( pcbIUScale, EDA_UNITS::MM, aValue, false );

    text.Replace( wxS( " " ), wxEmptyString );
    return text + wxS( "mm" );
}


/// The clause as the importer writes it
wxString clauseText( const wxChar* aName, const wxString& aArguments )
{
    return wxString( wxS( "(constraint " ) ) + aName + wxS( " " ) + aArguments + wxS( ")" );
}


/// Put `aClause` in place of the clause of that name, add it at the end, or take it out when aText is empty
void place( wxString& aBody, const wxChar* aName, const std::optional<wxString>& aText )
{
    std::vector<CLAUSE> clauses = findClauses( aBody );
    const CLAUSE*       existing = find( clauses, aName );

    if( existing )
    {
        if( aText )
        {
            aBody = aBody.Left( existing->m_start ) + *aText + aBody.Mid( existing->m_end );
        }
        else
        {
            // The whole line goes with it when nothing else is on it
            size_t start = existing->m_start;
            size_t end = existing->m_end;

            while( start > 0 && ( aBody[start - 1] == ' ' || aBody[start - 1] == '\t' ) )
                --start;

            if( start > 0 && aBody[start - 1] == '\n' )
            {
                --start;
            }
            else
            {
                while( end < aBody.length() && ( aBody[end] == ' ' || aBody[end] == '\t' ) )
                    ++end;
            }

            aBody = aBody.Left( start ) + aBody.Mid( end );
        }

        return;
    }

    if( !aText )
        return;

    wxString trimmed = aBody;

    trimmed.Trim( true );
    aBody = trimmed + ( trimmed.IsEmpty() ? wxS( "" ) : wxS( "\n" ) ) + *aText;
}

} // namespace


DRC_POLYGON_CONNECT DRC_POLYGON_CONNECT::Read( const wxString& aRuleBody )
{
    DRC_POLYGON_CONNECT values;
    std::vector<CLAUSE> clauses = findClauses( aRuleBody );

    if( const CLAUSE* clause = find( clauses, NAME_STYLE ) )
    {
        wxString style = argumentsOf( aRuleBody, *clause );

        if( !style.IsEmpty() )
            values.m_style = style;
    }

    if( const CLAUSE* clause = find( clauses, NAME_GAP ) )
        values.m_reliefGap = lengthOf( argumentsOf( aRuleBody, *clause ), nullptr );

    if( const CLAUSE* clause = find( clauses, NAME_WIDTH ) )
        values.m_spokeWidth = lengthOf( argumentsOf( aRuleBody, *clause ), nullptr );

    if( const CLAUSE* clause = find( clauses, NAME_SPOKES ) )
    {
        std::optional<wxString> count = boundOf( argumentsOf( aRuleBody, *clause ), nullptr );
        long                    number = 0;

        if( count && count->ToLong( &number ) )
            values.m_minimumSpokes = (int) number;
    }

    return values;
}


wxString DRC_POLYGON_CONNECT::Write( const wxString& aRuleBody, const DRC_POLYGON_CONNECT& aValues )
{
    wxString body = aRuleBody;

    // The word of each clause is kept when the rule has one, and is the importer's choice when it is new
    auto wordOf = [&]( const wxChar* aName, const wxString& aDefault )
    {
        std::vector<CLAUSE> clauses = findClauses( body );
        const CLAUSE*       clause = find( clauses, aName );
        wxString            word = aDefault;

        if( clause )
            boundOf( argumentsOf( body, *clause ), &word );

        return word;
    };

    std::optional<wxString> style;
    std::optional<wxString> gap;
    std::optional<wxString> width;
    std::optional<wxString> spokes;

    if( aValues.m_style )
        style = clauseText( NAME_STYLE, *aValues.m_style );

    if( aValues.m_reliefGap )
        gap = clauseText( NAME_GAP, wxS( "(" ) + wordOf( NAME_GAP, wxS( "min" ) ) + wxS( " " )
                                            + millimeters( *aValues.m_reliefGap ) + wxS( ")" ) );

    if( aValues.m_spokeWidth )
        width = clauseText( NAME_WIDTH, wxS( "(" ) + wordOf( NAME_WIDTH, wxS( "opt" ) ) + wxS( " " )
                                                + millimeters( *aValues.m_spokeWidth ) + wxS( ")" ) );

    if( aValues.m_minimumSpokes )
        spokes = clauseText( NAME_SPOKES, wxS( "(" ) + wordOf( NAME_SPOKES, wxS( "min" ) ) + wxS( " " )
                                                  + wxString::Format( wxS( "%d" ), *aValues.m_minimumSpokes )
                                                  + wxS( ")" ) );

    place( body, NAME_STYLE, style );
    place( body, NAME_GAP, gap );
    place( body, NAME_WIDTH, width );
    place( body, NAME_SPOKES, spokes );
    return body;
}


bool DRC_POLYGON_CONNECT::IsConnectBody( const wxString& aRuleBody )
{
    bool isOwnedFound = false;

    for( const CLAUSE& clause : findClauses( aRuleBody ) )
    {
        if( !isOwned( clause.m_name ) )
            return false;

        isOwnedFound = true;
    }

    return isOwnedFound;
}


wxString DRC_POLYGON_CONNECT::DefaultBody()
{
    DRC_POLYGON_CONNECT values;

    values.m_style = STYLE_RELIEF;
    values.m_reliefGap = pcbIUScale.mmToIU( 0.5 );
    values.m_spokeWidth = pcbIUScale.mmToIU( 0.25 );
    return Write( wxEmptyString, values );
}

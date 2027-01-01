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

#include <io/altium/altium_design_links.h>

#include <io/altium/altium_project_file.h>
#include <io/altium/altium_project_variants.h>

#include <wx/crt.h>
#include <wx/tokenzr.h>

#include <algorithm>
#include <set>

namespace
{

constexpr int ID_LENGTH = 8;

/// The start of a KIID made from an Altium id: the id's letters are the number the rest of it counts
const wxString ID_KIID_PREFIX = wxS( "a171c1d0-0000-4000-8000-" );

/// The start of the id of a sheet symbol on the sheet above the top-level sheets
const wxString TOP_SHEET_ID_PREFIX = wxS( "KITOP" );

} // namespace


bool IsAltiumId( const wxString& aId )
{
    return aId.length() == ID_LENGTH
           && std::all_of( aId.begin(), aId.end(),
                           []( wxUniChar aLetter )
                           {
                               return aLetter >= 'A' && aLetter <= 'Z';
                           } );
}


bool IsAltiumTopSheetId( const wxString& aId )
{
    return IsAltiumId( aId ) && aId.StartsWith( TOP_SHEET_ID_PREFIX );
}


KIID AltiumIdToKiid( const wxString& aId )
{
    wxCHECK( IsAltiumId( aId ), niluuid );

    unsigned long long number = 0;

    for( wxUniChar letter : aId )
        number = number * 26 + ( letter.GetValue() - 'A' );

    return KIID( ID_KIID_PREFIX + wxString::Format( wxS( "%012llx" ), number ) );
}


std::optional<std::string> AltiumIdOfKiid( const KIID& aKiid )
{
    const wxString     text = aKiid.AsString();
    unsigned long long number = 0;

    if( !text.StartsWith( ID_KIID_PREFIX ) || !text.Mid( ID_KIID_PREFIX.length() ).ToULongLong( &number, 16 ) )
        return std::nullopt;

    std::string id( ID_LENGTH, 'A' );

    for( int i = ID_LENGTH - 1; i >= 0; i-- )
    {
        id[i] = static_cast<char>( 'A' + number % 26 );
        number /= 26;
    }

    if( number != 0 )
        return std::nullopt;

    return id;
}


KIID_PATH AltiumFootprintPath( const wxString& aSourceUniqueId, const wxString& aSheetPath )
{
    wxArrayString levels = wxStringTokenize( aSourceUniqueId, wxS( "\\" ), wxTOKEN_STRTOK );

    KIID_PATH path;

    if( !levels.empty() && std::all_of( levels.begin(), levels.end(), IsAltiumId ) )
    {
        // the sheet above the top-level sheets is not one of the design's, and our import takes it away
        if( levels.size() > 1 && IsAltiumTopSheetId( levels[0] ) )
            levels.RemoveAt( 0 );

        for( const wxString& level : levels )
            path.push_back( AltiumIdToKiid( level ) );
    }
    else
    {
        path.push_back( KIID( aSheetPath ) );
        path.push_back( AltiumUniqueIdToKiid( aSourceUniqueId ) );
    }

    return path;
}


ALTIUM_UNIQUE_IDS::ALTIUM_UNIQUE_IDS( const std::vector<KIID>& aObjects )
{
    std::set<std::string> taken;
    std::set<wxString>    rest; // in the order of their text, which is the same at every export

    for( const KIID& object : aObjects )
    {
        if( std::optional<std::string> imported = AltiumIdOfKiid( object ) )
        {
            m_ids.emplace( object, *imported );
            taken.insert( *imported );
        }
        else
        {
            rest.insert( object.AsString() );
        }
    }

    for( const wxString& object : rest )
    {
        const std::string seed( object.utf8_str() );
        std::string       id = ALTIUM_PROJECT_FILE::UniqueId( seed );

        for( int again = 1; taken.count( id ); again++ )
            id = ALTIUM_PROJECT_FILE::UniqueId( seed + "#" + std::to_string( again ) );

        taken.insert( id );
        m_ids.emplace( KIID( object ), id );
    }
}


void ALTIUM_UNIQUE_IDS::AddTopSheets( const std::vector<KIID>& aSheets )
{
    std::set<std::string> taken;

    for( const auto& [object, id] : m_ids )
        taken.insert( id );

    for( const KIID& sheet : aSheets )
    {
        const std::string prefix( TOP_SHEET_ID_PREFIX.utf8_str() );
        const std::string seed( sheet.AsString().utf8_str() );
        std::string       id;

        // made from the sheet's own KIID, so that another top-level sheet leaves it as it is
        for( int attempt = 0; id.empty() || taken.count( id ); attempt++ )
        {
            const std::string made = ALTIUM_PROJECT_FILE::UniqueId( seed + std::to_string( attempt ) );
            id = prefix + made.substr( 0, ID_LENGTH - prefix.length() );
        }

        taken.insert( id );
        m_ids[sheet] = id;
        m_tops.insert( sheet );
    }
}


std::string ALTIUM_UNIQUE_IDS::IdOf( const KIID& aObject ) const
{
    if( auto found = m_ids.find( aObject ); found != m_ids.end() )
        return found->second;

    if( std::optional<std::string> imported = AltiumIdOfKiid( aObject ) )
        return *imported;

    return ALTIUM_PROJECT_FILE::UniqueId( std::string( aObject.AsString().utf8_str() ) );
}


/// A value as a field of the links' text, which tabs and line ends divide
static std::string escapedField( const wxString& aValue )
{
    wxString escaped = aValue;
    escaped.Replace( wxS( "\\" ), wxS( "\\\\" ) );
    escaped.Replace( wxS( "\t" ), wxS( "\\t" ) );
    escaped.Replace( wxS( "\n" ), wxS( "\\n" ) );
    escaped.Replace( wxS( "\r" ), wxS( "\\r" ) );
    return std::string( escaped.utf8_str() );
}


static wxString unescapedField( const wxString& aField )
{
    wxString value;

    for( size_t i = 0; i < aField.length(); i++ )
    {
        wxUniChar character = aField[i];

        if( character == '\\' && i + 1 < aField.length() )
        {
            character = aField[++i];

            if( character == 't' )
                character = '\t';
            else if( character == 'n' )
                character = '\n';
            else if( character == 'r' )
                character = '\r';
        }

        value += character;
    }

    return value;
}


std::string ALTIUM_BOARD_LINKS::ToText() const
{
    std::string text;

    for( const auto& [path, part] : m_parts )
        text += std::string( path.utf8_str() ) + "\t" + std::string( part.utf8_str() ) + "\n";

    for( const auto& [net, written] : m_netNames )
        text += "net\t" + std::string( net.utf8_str() ) + "\t" + std::string( written.utf8_str() ) + "\n";

    // a line of a part's source begins with "=", which no path does
    for( const auto& [part, source] : m_sources )
    {
        text += "=" + escapedField( part ) + "\t" + escapedField( source.m_library ) + "\t"
                + escapedField( source.m_symbol ) + "\t" + escapedField( source.m_description ) + "\t"
                + std::to_string( source.m_componentKind );

        for( const auto& [name, value] : source.m_parameters )
            text += "\t" + escapedField( name ) + "\t" + escapedField( value );

        text += "\n";
    }

    return text;
}


ALTIUM_BOARD_LINKS ALTIUM_BOARD_LINKS::FromText( const std::string& aText )
{
    ALTIUM_BOARD_LINKS links;

    for( const wxString& line : wxStringTokenize( wxString::FromUTF8( aText.c_str() ), wxS( "\n" ) ) )
    {
        // a line of a part's source begins with "=", which no path does
        if( line.StartsWith( wxS( "=" ) ) )
        {
            // every field, the empty ones too
            const wxArrayString fields = wxStringTokenize( line.Mid( 1 ), wxS( "\t" ), wxTOKEN_RET_EMPTY_ALL );

            if( fields.size() < 5 )
                continue;

            ALTIUM_PART_SOURCE& source = links.m_sources[unescapedField( fields[0] )];
            source.m_library = unescapedField( fields[1] );
            source.m_symbol = unescapedField( fields[2] );
            source.m_description = unescapedField( fields[3] );

            long kind = 0;
            fields[4].ToCLong( &kind );
            source.m_componentKind = static_cast<int>( kind );

            for( size_t i = 5; i + 1 < fields.size(); i += 2 )
                source.m_parameters.emplace_back( unescapedField( fields[i] ), unescapedField( fields[i + 1] ) );

            continue;
        }

        const wxString first = line.BeforeFirst( '\t' );
        const wxString rest = line.AfterFirst( '\t' );

        // a footprint's path begins with a slash
        if( first == wxS( "net" ) )
            links.m_netNames[rest.BeforeFirst( '\t' )] = rest.AfterFirst( '\t' );
        else
            links.m_parts[first] = rest;
    }

    return links;
}


std::string AltiumAnnotationText( const std::vector<ALTIUM_ANNOTATION_ENTRY>& aEntries )
{
    std::string text = "[DesignatorManager]\r\n";

    for( size_t i = 0; i < aEntries.size(); i++ )
    {
        const ALTIUM_ANNOTATION_ENTRY& entry = aEntries[i];
        const std::string              number = std::to_string( i );

        auto line = [&]( const char* aKey, const wxString& aValue )
        {
            text += aKey + number + "=" + std::string( aValue.utf8_str() ) + "\r\n";
        };

        line( "LogicalDesignator", entry.m_logicalDesignator );
        line( "LogicalPartID", wxString::Format( wxS( "%d" ), entry.m_unit ) );
        line( "DocumentName", entry.m_documentName );
        line( "ChannelName", entry.m_channelName );
        line( "UniqueID", entry.m_uniqueId );
        line( "PhysicalDesignator", entry.m_physicalDesignator );
        line( "PhysicalDesignatorLocked", wxS( "0" ) );
    }

    return text + "\r\n[SheetNumberManager]\r\nSheetNumberOrder=Display Order\r\nSheetNumberMethod=Increasing\r\n";
}


std::vector<ALTIUM_ANNOTATION_ENTRY> ParseAltiumAnnotation( const wxString& aText )
{
    std::map<long, ALTIUM_ANNOTATION_ENTRY> entries;
    bool                                    isDesignators = false;

    for( wxString line : wxStringTokenize( aText, wxS( "\r\n" ), wxTOKEN_STRTOK ) )
    {
        if( line.StartsWith( wxS( "[" ) ) )
        {
            isDesignators = line.CmpNoCase( wxS( "[DesignatorManager]" ) ) == 0;
            continue;
        }

        const wxString key = line.BeforeFirst( '=' );
        const wxString value = line.AfterFirst( '=' );
        size_t         digits = key.length();

        while( digits > 0 && wxIsdigit( key[digits - 1] ) )
            digits--;

        long number = 0;

        if( !isDesignators || !key.Mid( digits ).ToLong( &number ) )
            continue;

        const wxString           name = key.Left( digits ).Lower();
        ALTIUM_ANNOTATION_ENTRY& entry = entries[number];

        if( name == wxS( "logicaldesignator" ) )
            entry.m_logicalDesignator = value;
        else if( name == wxS( "logicalpartid" ) )
            entry.m_unit = wxAtoi( value );
        else if( name == wxS( "documentname" ) )
            entry.m_documentName = value;
        else if( name == wxS( "channelname" ) )
            entry.m_channelName = value;
        else if( name == wxS( "uniqueid" ) )
            entry.m_uniqueId = value;
        else if( name == wxS( "physicaldesignator" ) )
            entry.m_physicalDesignator = value;
    }

    std::vector<ALTIUM_ANNOTATION_ENTRY> found;

    for( const auto& [number, entry] : entries )
    {
        if( !entry.m_uniqueId.IsEmpty() && !entry.m_physicalDesignator.IsEmpty() )
            found.push_back( entry );
    }

    return found;
}

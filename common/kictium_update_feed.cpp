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

#include <kictium_update_feed.h>

#include <trace_helpers.h>

#include <json_common.h>

#include <wx/log.h>

#include <cstdlib>
#include <string_view>


wxString GetKictiumUpdateFeedUrl()
{
    return wxS( "https://recklesstechnology.com/updates/kictium.json" );
}


wxString GetKictiumTrustedPagePrefix()
{
    return wxS( "https://recklesstechnology.com/" );
}


std::vector<int> ParseKictiumVersion( const std::string& aVersion )
{
    std::vector<int> parts;
    size_t           position = 0;

    while( true )
    {
        size_t digitsEnd = position;

        while( digitsEnd < aVersion.size() && aVersion[digitsEnd] >= '0' && aVersion[digitsEnd] <= '9' )
            ++digitsEnd;

        if( digitsEnd == position || digitsEnd - position > 6 )
            return {};

        parts.push_back( std::atoi( aVersion.substr( position, digitsEnd - position ).c_str() ) );
        position = digitsEnd;

        if( position == aVersion.size() || aVersion[position] == '-' || aVersion[position] == '+' )
            break;

        if( aVersion[position] != '.' )
            return {};

        ++position;
    }

    if( parts.size() < 2 || parts.size() > 3 )
        return {};

    return parts;
}


int CompareKictiumVersions( const std::string& aLeft, const std::string& aRight )
{
    std::vector<int> left = ParseKictiumVersion( aLeft );
    std::vector<int> right = ParseKictiumVersion( aRight );

    if( left.empty() || right.empty() )
        return 0;

    left.resize( 3, 0 );
    right.resize( 3, 0 );

    for( size_t i = 0; i < 3; ++i )
    {
        if( left[i] != right[i] )
            return left[i] < right[i] ? -1 : 1;
    }

    return 0;
}


std::optional<KICTIUM_FEED_RELEASE> ParseKictiumFeed( int aHttpStatus, const std::string& aBody )
{
    if( aHttpStatus != 200 )
    {
        wxLogTrace( traceUpdateCheck, wxS( "The Kictium update feed gave no answer (HTTP status %d)." ), aHttpStatus );
        return std::nullopt;
    }

    nlohmann::json feed = nlohmann::json::parse( aBody, nullptr, false );

    if( !feed.is_object() )
    {
        wxLogTrace( traceUpdateCheck, wxS( "The Kictium update feed is not a JSON object." ) );
        return std::nullopt;
    }

    auto readString = []( const nlohmann::json& aObject, const char* aKey ) -> std::optional<std::string>
    {
        auto found = aObject.find( aKey );

        if( found == aObject.end() || !found->is_string() )
            return std::nullopt;

        return found->get<std::string>();
    };

    std::optional<std::string> version = readString( feed, "version" );
    std::optional<std::string> page = readString( feed, "page" );

    if( !version || ParseKictiumVersion( *version ).empty() )
    {
        wxLogTrace( traceUpdateCheck, wxS( "The Kictium update feed has no valid version." ) );
        return std::nullopt;
    }

    if( !page || !wxString::FromUTF8( *page ).StartsWith( GetKictiumTrustedPagePrefix() ) )
    {
        wxLogTrace( traceUpdateCheck, wxS( "The Kictium update feed has no page on the Reckless website." ) );
        return std::nullopt;
    }

    KICTIUM_FEED_RELEASE release;
    release.version = wxString::FromUTF8( *version );
    release.page = wxString::FromUTF8( *page );
    release.released = wxString::FromUTF8( readString( feed, "released" ).value_or( "" ) );
    release.summary = wxString::FromUTF8( readString( feed, "summary" ).value_or( "" ) );
    return release;
}


std::optional<KICTIUM_FEED_RELEASE> FindKictiumUpdate( int aHttpStatus, const std::string& aBody,
                                                       const std::string& aCurrentVersion )
{
    std::optional<KICTIUM_FEED_RELEASE> release = ParseKictiumFeed( aHttpStatus, aBody );

    if( !release )
        return std::nullopt;

    if( ParseKictiumVersion( aCurrentVersion ).empty() )
    {
        wxLogTrace( traceUpdateCheck,
                    wxS( "The running Kictium version is not a release version; no update is offered." ) );
        return std::nullopt;
    }

    if( CompareKictiumVersions( release->version.ToStdString(), aCurrentVersion ) <= 0 )
    {
        wxLogTrace( traceUpdateCheck, wxS( "Kictium %s is not newer than the one running." ), release->version );
        return std::nullopt;
    }

    return release;
}

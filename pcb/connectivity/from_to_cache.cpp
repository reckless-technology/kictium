/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <cstdio>
#include <memory>

#include <reporter.h>
#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <string_utils.h>

#include <pcbexpr_evaluator.h>

#include <connectivity/connectivity_data.h>
#include <connectivity/connectivity_algo.h>

#include <connectivity/from_to_cache.h>

#include <pcb_track.h>

#include <algorithm>
#include <queue>
#include <unordered_map>
#include <unordered_set>


void FROM_TO_CACHE::buildEndpointList()
{
    m_ftEndpoints.clear();

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            FT_ENDPOINT ent;
            ent.name = footprint->GetReference() + wxT( "-" ) + pad->GetNumber();
            ent.parent = pad;
            m_ftEndpoints.push_back( ent );
            ent.name = footprint->GetReference();
            ent.parent = pad;
            m_ftEndpoints.push_back( std::move( ent ) );
        }
    }
}


enum PATH_STATUS
{
    PS_OK = 0,
    PS_NO_PATH = -2
};


static bool doShareAnchor( CN_ITEM* aFirst, CN_ITEM* aSecond )
{
    for( const std::shared_ptr<CN_ANCHOR>& first : aFirst->Anchors() )
    {
        for( const std::shared_ptr<CN_ANCHOR>& second : aSecond->Anchors() )
        {
            if( first->Pos() == second->Pos() )
                return true;
        }
    }

    return false;
}


/**
 * Find the path from one item to another which an electrical signal takes.
 *
 * Items are connected where their copper touches, so a piece of track shorter than it is wide has neighbors which
 * touch each other past it.  The path therefore goes from end to end where it can: first the fewest steps between
 * items which share no end, then the shortest track.  Equal paths are settled by the items' identifiers, so one
 * board always gives one path.
 */
static PATH_STATUS uniquePathBetweenNodes( CN_ITEM* u, CN_ITEM* v, std::vector<CN_ITEM*>& outPath )
{
    // Steps between items without a shared end, length of track, number of items
    using COST = std::tuple<int, double, int>;

    // The order of entry settles equal costs, and items enter in the order of their identifiers
    using ENTRY = std::tuple<COST, uint64_t, CN_ITEM*>;

    std::priority_queue<ENTRY, std::vector<ENTRY>, std::greater<ENTRY>> queue;
    std::unordered_map<CN_ITEM*, std::pair<COST, CN_ITEM*>>             reached; // cost, and the item before
    std::unordered_set<CN_ITEM*>                                        settled;
    uint64_t                                                            entered = 0;

    reached[u] = { COST{ 0, 0.0, 0 }, nullptr };
    queue.emplace( COST{ 0, 0.0, 0 }, entered++, u );

    while( !queue.empty() )
    {
        const auto [cost, order, item] = queue.top();
        queue.pop();

        if( !settled.insert( item ).second )
            continue;

        if( item == v )
        {
            outPath.clear();

            for( CN_ITEM* step = v; step; step = reached.at( step ).second )
                outPath.push_back( step );

            std::reverse( outPath.begin(), outPath.end() );
            return PS_OK;
        }

        std::vector<CN_ITEM*> neighbors = item->ConnectedItems();

        std::sort( neighbors.begin(), neighbors.end(),
                   []( CN_ITEM* aFirst, CN_ITEM* aSecond )
                   {
                       return aFirst->Parent()->m_Uuid < aSecond->Parent()->m_Uuid;
                   } );

        for( CN_ITEM* next : neighbors )
        {
            if( settled.contains( next ) )
                continue;

            COST through = cost;
            std::get<0>( through ) += doShareAnchor( item, next ) ? 0 : 1;
            std::get<2>( through ) += 1;

            if( next->Parent()->Type() == PCB_TRACE_T || next->Parent()->Type() == PCB_ARC_T )
                std::get<1>( through ) += static_cast<PCB_TRACK*>( next->Parent() )->GetLength();

            auto found = reached.find( next );

            if( found == reached.end() || through < found->second.first )
            {
                reached[next] = { through, item };
                queue.emplace( through, entered++, next );
            }
        }
    }

    return PS_NO_PATH;
}


int FROM_TO_CACHE::cacheFromToPaths( const wxString& aFrom, const wxString& aTo )
{
    std::vector<FT_PATH>                  paths;
    std::shared_ptr<CONNECTIVITY_DATA>    connectivity = m_board->GetConnectivity();
    std::shared_ptr<CN_CONNECTIVITY_ALGO> cnAlgo = connectivity->GetConnectivityAlgo();

    for( FT_ENDPOINT& endpoint : m_ftEndpoints )
    {
        if( WildCompareString( aFrom, endpoint.name, false ) )
        {
            FT_PATH p;
            p.net = endpoint.parent->GetNetCode();
            p.from = endpoint.parent;
            p.to = nullptr;
            paths.push_back( std::move( p ) );
        }
    }

    for( FT_PATH& path : paths )
    {
        int count = 0;

        wxString fromName = path.from->GetParentFootprint()->GetReference() + wxT( "-" ) + path.from->GetNumber();

        auto padCandidates = connectivity->GetConnectedItems( path.from, EXCLUDE_ZONES );
        PAD* toPad = nullptr;

        for( BOARD_CONNECTED_ITEM* pitem : padCandidates )
        {
            if( pitem == path.from )
                continue;

            if( pitem->Type() != PCB_PAD_T )
                continue;

            const PAD* pad = static_cast<const PAD*>( pitem );

            wxString toName = pad->GetParentFootprint()->GetReference() + wxT( "-" ) + pad->GetNumber();

            for( const FT_ENDPOINT& endpoint : m_ftEndpoints )
            {
                if( pad == endpoint.parent )
                {
                    if( WildCompareString( aTo, endpoint.name, false ) )
                    {
                        count++;
                        toPad = endpoint.parent;

                        path.to = toPad;
                        path.fromName = fromName;
                        path.toName = toName;
                        path.fromWildcard = aFrom;
                        path.toWildcard = aTo;

                        if( count >= 2 )
                        {
                            // fixme: report this somewhere?
                            path.to = nullptr;
                        }
                    }
                }
            }
        }
    }

    int newPaths = 0;

    for( FT_PATH& path : paths )
    {
        if( !path.from || !path.to )
            continue;

        CN_ITEM*              cnFrom = cnAlgo->ItemEntry( path.from ).GetItems().front();
        CN_ITEM*              cnTo = cnAlgo->ItemEntry( path.to ).GetItems().front();
        std::vector<CN_ITEM*> upath;

        auto result = uniquePathBetweenNodes( cnFrom, cnTo, upath );

        path.isUnique = result == PS_OK;

        if( result == PS_NO_PATH )
            continue;

        for( const CN_ITEM* item : upath )
            path.pathItems.insert( item->Parent() );

        m_ftPaths.push_back( path );
        newPaths++;
    }

    return newPaths;
}

bool FROM_TO_CACHE::IsOnFromToPath( BOARD_CONNECTED_ITEM* aItem, const wxString& aFrom, const wxString& aTo )
{
    std::lock_guard<std::recursive_mutex> lock( m_mutex );

    int nFromTosFound = 0;

    if( !m_board )
        return false;

    for( int attempt = 0; attempt < 2; attempt++ )
    {
        // item already belongs to path
        for( FT_PATH& ftPath : m_ftPaths )
        {
            if( aFrom == ftPath.fromWildcard && aTo == ftPath.toWildcard )
            {
                nFromTosFound++;

                if( ftPath.pathItems.count( aItem ) )
                    return true;
            }
        }

        if( !nFromTosFound )
            cacheFromToPaths( aFrom, aTo );
        else
            return false;
    }

    return false;
}


void FROM_TO_CACHE::Rebuild( BOARD* aBoard )
{
    std::lock_guard<std::recursive_mutex> lock( m_mutex );

    m_board = aBoard;
    buildEndpointList();
    m_ftPaths.clear();
}


FROM_TO_CACHE::FT_PATH* FROM_TO_CACHE::QueryFromToPath( const std::set<BOARD_CONNECTED_ITEM*>& aItems )
{
    std::lock_guard<std::recursive_mutex> lock( m_mutex );

    for( FT_PATH& ftPath : m_ftPaths )
    {
        if( ftPath.pathItems == aItems )
            return &ftPath;
    }

    return nullptr;
}

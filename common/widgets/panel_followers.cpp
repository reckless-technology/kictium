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
#include <widgets/panel_followers.h>

#include <algorithm>


void PANEL_FOLLOWERS::Add( const void* aOwner, const std::function<void()>& aFollow )
{
    Remove( aOwner );
    m_followers.emplace_back( aOwner, aFollow );
}


void PANEL_FOLLOWERS::Remove( const void* aOwner )
{
    std::erase_if( m_followers,
                   [aOwner]( const std::pair<const void*, std::function<void()>>& aFollower )
                   {
                       return aFollower.first == aOwner;
                   } );
}


void PANEL_FOLLOWERS::RunAll()
{
    std::vector<const void*> owners;

    for( const auto& [owner, follow] : m_followers )
        owners.push_back( owner );

    for( const void* owner : owners )
    {
        auto found = std::find_if( m_followers.begin(), m_followers.end(),
                                   [owner]( const std::pair<const void*, std::function<void()>>& aFollower )
                                   {
                                       return aFollower.first == owner;
                                   } );

        if( found == m_followers.end() )
            continue;

        // A copy, as the follow may remove its own entry while it runs
        std::function<void()> follow = found->second;
        follow();
    }
}

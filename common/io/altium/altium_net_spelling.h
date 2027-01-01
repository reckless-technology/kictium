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

#pragma once

#include <algorithm>
#include <map>

#include <wx/string.h>


/**
 * The spellings one Altium net's name has.  Altium ignores case in net names, so an import must pick one: a power
 * port's, else a port's or sheet entry's, else any; of those the most frequent, and of those alike the first in order.
 */
class ALTIUM_NET_SPELLING
{
public:
    /// What has the spelling, the first to be taken first
    enum RANK
    {
        POWER,
        PORT,
        LABEL
    };

    void Add( const wxString& aSpelling, RANK aRank )
    {
        auto [it, isNew] = m_spellings.try_emplace( aSpelling, USE{ aRank, 0 } );

        it->second.m_rank = std::min( it->second.m_rank, aRank );
        it->second.m_count++;
    }

    wxString Chosen() const
    {
        auto best = m_spellings.begin();

        for( auto it = m_spellings.begin(); it != m_spellings.end(); ++it )
        {
            if( it->second.m_rank < best->second.m_rank
                || ( it->second.m_rank == best->second.m_rank && it->second.m_count > best->second.m_count ) )
            {
                best = it;
            }
        }

        return best == m_spellings.end() ? wxString() : best->first;
    }

    bool IsEmpty() const { return m_spellings.empty(); }

    bool HasSeveral() const { return m_spellings.size() > 1; }

    /// The spellings, each in quotes
    wxString Quoted() const
    {
        wxString list;

        for( const auto& [spelling, use] : m_spellings )
            list << ( list.IsEmpty() ? wxS( "\"" ) : wxS( ", \"" ) ) << spelling << wxS( "\"" );

        return list;
    }

private:
    struct USE
    {
        RANK m_rank;
        int  m_count;
    };

    std::map<wxString, USE> m_spellings;
};

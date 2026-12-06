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

#include <selection_memory.h>

#include <algorithm>
#include <unordered_set>

#include <wx/translation.h>
#include <wx/intl.h>


bool SELECTION_MEMORY::IsValidSlot( int aSlot )
{
    return aSlot >= 0 && aSlot < SLOT_COUNT;
}


bool SELECTION_MEMORY::Store( int aSlot, const std::vector<KIID>& aItems )
{
    if( !IsValidSlot( aSlot ) || m_isLocked[aSlot] )
        return false;

    m_slots[aSlot].clear();
    ++m_generation;
    Add( aSlot, aItems );
    return true;
}


bool SELECTION_MEMORY::Add( int aSlot, const std::vector<KIID>& aItems )
{
    if( !IsValidSlot( aSlot ) || m_isLocked[aSlot] )
        return false;

    std::vector<KIID>&       slot = m_slots[aSlot];
    std::unordered_set<KIID> held( slot.begin(), slot.end() );

    for( const KIID& item : aItems )
    {
        if( held.insert( item ).second )
            slot.push_back( item );
    }

    ++m_generation;

    return true;
}


bool SELECTION_MEMORY::Clear( int aSlot )
{
    if( !IsValidSlot( aSlot ) || m_isLocked[aSlot] )
        return false;

    m_slots[aSlot].clear();
    ++m_generation;
    return true;
}


void SELECTION_MEMORY::ClearAll()
{
    for( int slot = 0; slot < SLOT_COUNT; ++slot )
        Clear( slot );
}


void SELECTION_MEMORY::Reset()
{
    for( int slot = 0; slot < SLOT_COUNT; ++slot )
    {
        m_slots[slot].clear();
        m_isLocked[slot] = false;
    }

    ++m_generation;
}


bool SELECTION_MEMORY::BindDocument( const void* aDocument )
{
    if( aDocument == m_document )
        return false;

    const bool isFirst = m_document == nullptr;

    m_document = aDocument;

    if( isFirst )
        return false;

    Reset();
    return true;
}


const std::vector<KIID>& SELECTION_MEMORY::Items( int aSlot ) const
{
    static const std::vector<KIID> none;
    return IsValidSlot( aSlot ) ? m_slots[aSlot] : none;
}


std::vector<KIID> SELECTION_MEMORY::Recall( int aSlot, const ITEM_EXISTS& aItemExists )
{
    if( !IsValidSlot( aSlot ) )
        return {};

    std::vector<KIID>& slot = m_slots[aSlot];

    if( aItemExists )
    {
        // A locked slot keeps what it holds, but a recall still returns only what exists
        std::vector<KIID> existing;

        for( const KIID& item : slot )
        {
            if( aItemExists( item ) )
                existing.push_back( item );
        }

        if( !m_isLocked[aSlot] && existing.size() != slot.size() )
        {
            slot = existing;
            ++m_generation;
        }

        return existing;
    }

    return slot;
}


int SELECTION_MEMORY::Count( int aSlot, const ITEM_EXISTS& aItemExists ) const
{
    if( !IsValidSlot( aSlot ) )
        return 0;

    if( !aItemExists )
        return static_cast<int>( m_slots[aSlot].size() );

    return static_cast<int>( std::count_if( m_slots[aSlot].begin(), m_slots[aSlot].end(), aItemExists ) );
}


bool SELECTION_MEMORY::IsEmpty( int aSlot ) const
{
    return Count( aSlot ) == 0;
}


void SELECTION_MEMORY::SetLocked( int aSlot, bool aIsLocked )
{
    if( IsValidSlot( aSlot ) )
    {
        m_isLocked[aSlot] = aIsLocked;
        ++m_generation;
    }
}


bool SELECTION_MEMORY::IsLocked( int aSlot ) const
{
    return IsValidSlot( aSlot ) && m_isLocked[aSlot];
}


wxString SELECTION_MEMORY::StatusText( int aSlot, const ITEM_EXISTS& aItemExists ) const
{
    const int count = Count( aSlot, aItemExists );

    if( count == 0 )
        return wxString::Format( _( "Memory %d is empty" ), aSlot + 1 );

    return wxString::Format( count == 1 ? _( "%d Object" ) : _( "%d Objects" ), count );
}

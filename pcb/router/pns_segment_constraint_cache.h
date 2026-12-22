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

#ifndef PNS_SEGMENT_CONSTRAINT_CACHE_H
#define PNS_SEGMENT_CONSTRAINT_CACHE_H

#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <wx/debug.h>

#include <drc/drc_rule.h>
#include <math/vector2d.h>

namespace PNS
{

/**
 * The rules' answer for one segment of a line against one other item, kept for the routing session.
 *
 * A segment is known by its two end points and a context: a number the caller gives to everything else the rules see,
 * the line's net, width and layer, the kind of constraint and the other item. The caller numbers the contexts, and
 * must call Clear() whenever it reuses a number for a different context.
 *
 * An entry takes 24 bytes in one flat array: the rules give only a few different answers, so an entry holds the index
 * of its answer in a list of them. The array grows by doubling up to the capacity given to the constructor; when it is
 * three quarters full at that capacity, it is emptied and starts filling again, so the cache never holds more than
 * three quarters of its capacity in entries.
 */
class SEGMENT_CONSTRAINT_CACHE
{
public:
    /**
     * @param aMaxCapacity the most entries the array is given room for: a power of two, at least MIN_CAPACITY
     */
    explicit SEGMENT_CONSTRAINT_CACHE( size_t aMaxCapacity ) :
            m_maxCapacity( aMaxCapacity ),
            m_count( 0 )
    {
        wxASSERT_MSG( std::has_single_bit( aMaxCapacity ) && aMaxCapacity >= MIN_CAPACITY,
                      wxT( "The capacity must be a power of two, at least MIN_CAPACITY" ) );
    }

    /**
     * @return the answer stored for the segment, or null. It stays valid until the next call of Insert() or Clear().
     */
    const DRC_CONSTRAINT* Find( uint32_t aContext, const VECTOR2I& aStart, const VECTOR2I& aEnd ) const
    {
        if( m_entries.empty() )
            return nullptr;

        const size_t mask = m_entries.size() - 1;

        for( size_t slot = hash( aContext, aStart, aEnd ) & mask;; slot = ( slot + 1 ) & mask )
        {
            const ENTRY& entry = m_entries[slot];

            if( entry.constraint == EMPTY )
                return nullptr;

            if( entry.context == aContext && entry.start == aStart && entry.end == aEnd )
                return &m_constraints[entry.constraint];
        }
    }

    /**
     * Store the answer for a segment that Find() did not find.
     *
     * @return the stored answer, valid until the next call of Insert() or Clear()
     */
    const DRC_CONSTRAINT& Insert( uint32_t aContext, const VECTOR2I& aStart, const VECTOR2I& aEnd,
                                  const DRC_CONSTRAINT& aConstraint )
    {
        if( ( m_count + 1 ) * 4 > m_entries.size() * 3 )
        {
            if( m_entries.size() < m_maxCapacity )
                grow();
            else
                Clear();
        }

        const uint32_t constraint = intern( aConstraint );
        const size_t   mask = m_entries.size() - 1;
        size_t         slot = hash( aContext, aStart, aEnd ) & mask;

        while( m_entries[slot].constraint != EMPTY )
            slot = ( slot + 1 ) & mask;

        m_entries[slot] = ENTRY{ aContext, constraint, aStart, aEnd };
        m_count++;
        return m_constraints[constraint];
    }

    /**
     * Forget every entry and answer, and keep the array's room for the next ones.
     */
    void Clear()
    {
        if( m_count > 0 )
            std::fill( m_entries.begin(), m_entries.end(), ENTRY() );

        m_count = 0;
        m_constraints.clear();
    }

    /**
     * Forget every entry and answer, and give the array's memory back.
     */
    void Release()
    {
        std::vector<ENTRY>().swap( m_entries );
        m_count = 0;
        m_constraints.clear();
    }

    size_t Size() const { return m_count; }

    size_t Capacity() const { return m_entries.size(); }

    /// The most entries the cache holds before it empties itself
    size_t MaxSize() const { return m_maxCapacity / 4 * 3; }

private:
    static constexpr uint32_t EMPTY = UINT32_MAX;

    /// The most different answers kept; past this the cache empties itself, so a search of them stays short
    static constexpr size_t MAX_CONSTRAINTS = 1024;

    struct ENTRY
    {
        uint32_t context = 0;
        uint32_t constraint = EMPTY;
        VECTOR2I start;
        VECTOR2I end;
    };

    static size_t hash( uint32_t aContext, const VECTOR2I& aStart, const VECTOR2I& aEnd )
    {
        auto pack = []( const VECTOR2I& aPoint )
        {
            return static_cast<uint64_t>( static_cast<uint32_t>( aPoint.x ) )
                   | static_cast<uint64_t>( static_cast<uint32_t>( aPoint.y ) ) << 32;
        };

        uint64_t retval = ( aContext + 1 ) * 0x9E3779B97F4A7C15ULL;
        retval = ( retval ^ pack( aStart ) ) * 0xBF58476D1CE4E5B9ULL;
        retval ^= retval >> 31;
        retval = ( retval ^ pack( aEnd ) ) * 0x94D049BB133111EBULL;

        // A slot is the low bits of the hash, and a product's low bits do not depend on the high bits of its factors.
        // So the high half is folded onto the low half, spread by one more product, and folded again.
        retval ^= retval >> 32;
        retval *= 0xBF58476D1CE4E5B9ULL;
        retval ^= retval >> 32;
        return static_cast<size_t>( retval );
    }

    static bool isSameConstraint( const DRC_CONSTRAINT& aA, const DRC_CONSTRAINT& aB )
    {
        const MINOPTMAX<int>& a = aA.GetValue();
        const MINOPTMAX<int>& b = aB.GetValue();

        if( aA.m_Type != aB.m_Type || aA.GetParentRule() != aB.GetParentRule() || a.IsNull() != b.IsNull()
            || a.HasMin() != b.HasMin() || a.HasOpt() != b.HasOpt() || a.HasMax() != b.HasMax() || a.Min() != b.Min()
            || a.Opt() != b.Opt() || a.Max() != b.Max() || aA.GetMinRule() != aB.GetMinRule()
            || aA.GetOptRule() != aB.GetOptRule() || aA.GetMaxRule() != aB.GetMaxRule()
            || aA.m_DisallowFlags != aB.m_DisallowFlags || aA.m_ZoneConnection != aB.m_ZoneConnection
            || aA.m_Test != aB.m_Test || aA.m_ImplicitMin != aB.m_ImplicitMin
            || aA.m_ReferenceLayer != aB.m_ReferenceLayer || aA.m_ReferenceNet != aB.m_ReferenceNet )
        {
            return false;
        }

        for( size_t option = 0; option < static_cast<size_t>( DRC_CONSTRAINT::OPTIONS::NUM_OPTIONS ); option++ )
        {
            if( aA.GetOption( static_cast<DRC_CONSTRAINT::OPTIONS>( option ) )
                != aB.GetOption( static_cast<DRC_CONSTRAINT::OPTIONS>( option ) ) )
            {
                return false;
            }
        }

        // The name is the parent rule's when there is one
        return aA.GetParentRule() || aA.GetName() == aB.GetName();
    }

    uint32_t intern( const DRC_CONSTRAINT& aConstraint )
    {
        for( size_t i = 0; i < m_constraints.size(); i++ )
        {
            if( isSameConstraint( m_constraints[i], aConstraint ) )
                return static_cast<uint32_t>( i );
        }

        if( m_constraints.size() >= MAX_CONSTRAINTS )
            Clear();

        m_constraints.push_back( aConstraint );
        return static_cast<uint32_t>( m_constraints.size() - 1 );
    }

    void grow()
    {
        std::vector<ENTRY> old( m_entries.empty() ? MIN_CAPACITY : m_entries.size() * 2 );
        old.swap( m_entries );

        const size_t mask = m_entries.size() - 1;

        for( const ENTRY& entry : old )
        {
            if( entry.constraint == EMPTY )
                continue;

            size_t slot = hash( entry.context, entry.start, entry.end ) & mask;

            while( m_entries[slot].constraint != EMPTY )
                slot = ( slot + 1 ) & mask;

            m_entries[slot] = entry;
        }
    }

    static constexpr size_t MIN_CAPACITY = 1024;

    size_t                      m_maxCapacity;
    size_t                      m_count;
    std::vector<ENTRY>          m_entries;
    std::vector<DRC_CONSTRAINT> m_constraints;
};

} // namespace PNS

#endif // PNS_SEGMENT_CONSTRAINT_CACHE_H

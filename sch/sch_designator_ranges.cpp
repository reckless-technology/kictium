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

#include "sch_designator_ranges.h"

#include <algorithm>
#include <set>

#include <refdes_tracker.h>
#include <sch_reference_list.h>
#include <sch_symbol.h>


namespace
{
constexpr int NO_END = std::numeric_limits<int>::max();

/// The width others keep out of above the only start
constexpr int SINGLE_RANGE_WIDTH = 100;


bool contains( const std::vector<KIID_PATH>& aSheets, const KIID_PATH& aSheet )
{
    return std::find( aSheets.begin(), aSheets.end(), aSheet ) != aSheets.end();
}


/// Whether one of the sheets is above all the others
bool isModule( const std::vector<KIID_PATH>& aSheets )
{
    const KIID_PATH& top = *std::min_element( aSheets.begin(), aSheets.end(),
                                              []( const KIID_PATH& aLeft, const KIID_PATH& aRight )
                                              {
                                                  return aLeft.size() < aRight.size();
                                              } );

    return std::all_of( aSheets.begin(), aSheets.end(),
                        [&top]( const KIID_PATH& aSheet )
                        {
                            return std::equal( top.begin(), top.end(), aSheet.begin(),
                                               aSheet.begin() + std::min( top.size(), aSheet.size() ) );
                        } );
}


/// Whether the reference holds a number which annotation keeps
bool isHeld( const SCH_REFERENCE& aReference )
{
    return !aReference.IsNew() && aReference.GetRefNumberValue() > 0;
}
} // namespace


int SCH_DESIGNATOR_RANGES::LargestCount( const std::vector<KIID_PATH>&     aSheets,
                                         const std::vector<SCH_REFERENCE>& aReferences )
{
    std::map<wxString, int> singles;

    // of each multi-unit symbol (prefix, library symbol and value), how many of each unit
    std::map<std::pair<wxString, wxString>, std::map<int, int>> units;

    for( const SCH_REFERENCE& reference : aReferences )
    {
        if( !contains( aSheets, reference.GetSheetPath().Path() ) )
            continue;

        if( !reference.GetLibPart() || !reference.IsMultiUnit() )
        {
            singles[reference.GetRef()]++;
            continue;
        }

        const wxString kind = reference.GetSymbol()->GetLibId().Format().wx_str() + wxS( "\n" ) + reference.GetValue();

        units[{ reference.GetRef(), kind }][reference.GetUnit()]++;
    }

    for( const auto& [key, ofUnit] : units )
    {
        int most = 0;

        for( const auto& [unit, count] : ofUnit )
            most = std::max( most, count );

        singles[key.first] += most;
    }

    int largest = 0;

    for( const auto& [prefix, count] : singles )
        largest = std::max( largest, count );

    return largest;
}


SCH_DESIGNATOR_RANGES::SCH_DESIGNATOR_RANGES( const std::map<KIID_PATH, int>&   aStarts,
                                              const std::vector<SCH_REFERENCE>& aReferences,
                                              const REFDES_TRACKER* aTracker, int aPageStep )
{
    std::map<int, std::vector<KIID_PATH>> byStart;

    for( const auto& [sheet, start] : aStarts )
        byStart[std::max( 1, start )].push_back( sheet );

    for( const auto& [start, sheets] : byStart )
    {
        RANGE range;
        range.m_first = start;
        range.m_sheets = sheets;

        if( !m_ranges.empty() )
        {
            m_ranges.back().m_last = start - 1;
            m_ranges.back().m_keptUpTo = start - 1;
        }

        m_ranges.push_back( range );

        if( !isModule( sheets ) )
        {
            SCH_RANGE_PROBLEM problem;
            problem.m_kind = SCH_RANGE_PROBLEM::KIND::SAME_START;
            problem.m_sheets = sheets;
            problem.m_first = start;
            m_problems.push_back( problem );
        }
    }

    if( m_ranges.empty() )
        return;

    // The highest range: its own sheets have no end, and others keep out of what it needs
    RANGE&    highest = m_ranges.back();
    const int gap = m_ranges.size() > 1 ? highest.m_first - m_ranges[m_ranges.size() - 2].m_first : SINGLE_RANGE_WIDTH;

    highest.m_last = NO_END;
    highest.m_keptUpTo = highest.m_first + gap - 1;

    // Numbering by sheet number, a page's own start is a boundary too
    if( aPageStep > 0 )
    {
        int nextPage = NO_END;

        for( const SCH_REFERENCE& reference : aReferences )
        {
            const int pageStart = reference.GetSheetNumber() * aPageStep + 1;

            if( pageStart > highest.m_first && !aStarts.contains( reference.GetSheetPath().Path() ) )
                nextPage = std::min( nextPage, pageStart );
        }

        if( nextPage != NO_END )
            highest.m_keptUpTo = nextPage - 1;
    }

    std::map<wxString, std::set<int>> foreign;
    std::map<wxString, std::set<int>> own;
    const bool                        isRetiring = aTracker && !aTracker->GetReuseRefDes();
    std::map<wxString, int>           wanted;

    for( const SCH_REFERENCE& reference : aReferences )
    {
        const bool isOwn = contains( highest.m_sheets, reference.GetSheetPath().Path() );

        if( isOwn )
            wanted[reference.GetRef()] = 0;

        if( isHeld( reference ) )
            ( isOwn ? own : foreign )[reference.GetRef()].insert( reference.GetRefNumberValue() );
    }

    for( auto& [prefix, count] : wanted )
    {
        std::vector<SCH_REFERENCE> ofPrefix;

        for( const SCH_REFERENCE& reference : aReferences )
        {
            if( reference.GetRef() == prefix )
                ofPrefix.push_back( reference );
        }

        count = LargestCount( highest.m_sheets, ofPrefix );

        int end = highest.m_first;

        // Its own sheets step over what others hold and what was retired, so neither counts
        for( int free = 0; free < count; ++end )
        {
            const bool isRetired =
                    isRetiring && !own[prefix].contains( end )
                    && aTracker->Contains( ( prefix + wxString::Format( wxS( "%d" ), end ) ).ToStdString() );

            if( !foreign[prefix].contains( end ) && !isRetired )
                ++free;
        }

        highest.m_keptUpTo = std::max( highest.m_keptUpTo, end - 1 );
    }

    // What existed before and is not where its sheet's numbers are
    for( const RANGE& range : m_ranges )
    {
        SCH_RANGE_PROBLEM problem;
        problem.m_kind = SCH_RANGE_PROBLEM::KIND::OUTSIDE_RANGE;
        problem.m_sheets = range.m_sheets;
        problem.m_first = range.m_first;
        problem.m_last = range.m_last;

        for( const SCH_REFERENCE& reference : aReferences )
        {
            if( !isHeld( reference ) )
                continue;

            const int  number = reference.GetRefNumberValue();
            const bool isOwn = contains( range.m_sheets, reference.GetSheetPath().Path() );
            const bool isOutside = isOwn && ( number < range.m_first || number > range.m_last );
            const bool isIntruder = !isOwn && number >= range.m_first && number <= range.m_keptUpTo;

            if( isOutside || isIntruder )
                problem.m_designators.push_back( reference.GetRef() + wxString::Format( wxS( "%d" ), number ) );
        }

        if( !problem.m_designators.empty() )
            m_problems.push_back( problem );
    }

    // Numbers used before, which may not be used again, are remembered for the messages
    if( aTracker && !aTracker->GetReuseRefDes() )
        m_usedBefore = aTracker->Clone();

    for( const SCH_REFERENCE& reference : aReferences )
    {
        if( isHeld( reference ) )
            m_held[reference.GetRef()][reference.GetRefNumberValue()] = reference.GetSheetPath().Path();
    }
}


const SCH_DESIGNATOR_RANGES::RANGE* SCH_DESIGNATOR_RANGES::rangeOf( const KIID_PATH& aSheet ) const
{
    for( const RANGE& range : m_ranges )
    {
        if( contains( range.m_sheets, aSheet ) )
            return &range;
    }

    return nullptr;
}


bool SCH_DESIGNATOR_RANGES::Allows( const KIID_PATH& aSheet, int aNumber ) const
{
    if( const RANGE* own = rangeOf( aSheet ) )
        return aNumber >= own->m_first && aNumber <= own->m_last;

    return std::none_of( m_ranges.begin(), m_ranges.end(),
                         [aNumber]( const RANGE& aRange )
                         {
                             return aNumber >= aRange.m_first && aNumber <= aRange.m_keptUpTo;
                         } );
}


int SCH_DESIGNATOR_RANGES::LastNumber( const KIID_PATH& aSheet ) const
{
    const RANGE* own = rangeOf( aSheet );

    return own ? own->m_last : NO_END;
}


void SCH_DESIGNATOR_RANGES::AddMisfit( const KIID_PATH& aSheet, const wxString& aPrefix )
{
    const RANGE* range = rangeOf( aSheet );

    if( !range )
        return;

    for( SCH_RANGE_PROBLEM& problem : m_problems )
    {
        if( problem.m_kind == SCH_RANGE_PROBLEM::KIND::DOES_NOT_FIT && problem.m_first == range->m_first
            && problem.m_prefix == aPrefix )
        {
            problem.m_count++;

            if( !contains( problem.m_sheets, aSheet ) )
                problem.m_sheets.push_back( aSheet );

            return;
        }
    }

    SCH_RANGE_PROBLEM problem;
    problem.m_kind = SCH_RANGE_PROBLEM::KIND::DOES_NOT_FIT;
    problem.m_sheets = { aSheet };
    problem.m_prefix = aPrefix;
    problem.m_count = 1;
    problem.m_first = range->m_first;
    problem.m_last = range->m_last;

    // What holds the numbers of the range: other sheets, and numbers retired
    for( int number = range->m_first; number <= range->m_last; ++number )
    {
        const auto ofPrefix = m_held.find( aPrefix );
        const auto holder =
                ofPrefix == m_held.end() ? std::map<int, KIID_PATH>::const_iterator() : ofPrefix->second.find( number );

        if( ofPrefix != m_held.end() && holder != ofPrefix->second.end() )
        {
            if( !contains( range->m_sheets, holder->second ) && !contains( problem.m_holders, holder->second ) )
                problem.m_holders.push_back( holder->second );
        }
        else if( m_usedBefore
                 && m_usedBefore->Contains( ( aPrefix + wxString::Format( wxS( "%d" ), number ) ).ToStdString() ) )
        {
            problem.m_retired++;
        }
    }

    m_problems.push_back( problem );
}


std::vector<SCH_RANGE_PROBLEM> SCH_DESIGNATOR_RANGES::Problems() const
{
    return m_problems;
}

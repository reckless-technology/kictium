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

#include "board_positional_reannotate.h"

#include <algorithm>
#include <cmath>

#include <board.h>
#include <commit.h>
#include <footprint.h>
#include <string_utils.h>
#include <wx/datetime.h>
#include <wx/ffile.h>
#include <wx/filename.h>


wxString PositionalReannotatePrefix( const wxString& aReference )
{
    size_t   firstDigit = aReference.find_first_of( wxS( "0123456789" ) );
    wxString prefix = firstDigit == wxString::npos ? aReference : aReference.Left( firstDigit );

    while( prefix.EndsWith( wxS( "?" ) ) )
        prefix.RemoveLast();

    return prefix;
}


namespace
{
/// A reference that takes part: not empty and not a power symbol or other hidden designator.
bool isRenumberable( const wxString& aReference )
{
    return !aReference.IsEmpty() && !aReference.StartsWith( wxS( "#" ) );
}


bool isInScope( const POSITIONAL_PART& aPart, POSITIONAL_SCOPE aScope )
{
    switch( aScope )
    {
    case POSITIONAL_SCOPE::TOP_THEN_BOTTOM: return true;
    case POSITIONAL_SCOPE::TOP_ONLY: return aPart.isTop;
    case POSITIONAL_SCOPE::BOTTOM_ONLY: return !aPart.isTop;
    case POSITIONAL_SCOPE::SELECTED_ONLY: return aPart.isSelected;
    }

    return false;
}


/// The two sort keys of a part in the order in which a person looks at the side, as in Altium: Y points up, and
/// seen from below X is mirrored. The first is the row or column key and the second orders within it.
struct SORT_KEYS
{
    long long primary;
    long long secondary;
    long long tieBreak; ///< The other axis, so that equal keys order the same way every time
    size_t    index;
};


SORT_KEYS makeKeys( const POSITIONAL_PART& aPart, size_t aIndex, POSITIONAL_ORDER aOrder )
{
    long long x = aPart.isTop ? aPart.position.x : -(long long) aPart.position.x;
    long long y = -(long long) aPart.position.y;

    switch( aOrder )
    {
    case POSITIONAL_ORDER::X_ASCENDING_THEN_Y_DESCENDING: return { x, -y, y, aIndex };
    case POSITIONAL_ORDER::Y_ASCENDING_THEN_X_ASCENDING: return { y, x, x, aIndex };
    case POSITIONAL_ORDER::Y_DESCENDING_THEN_X_ASCENDING: return { -y, x, x, aIndex };
    case POSITIONAL_ORDER::X_ASCENDING_THEN_Y_ASCENDING:
    default: return { x, y, y, aIndex };
    }
}


/// Order the parts of one side: by the primary key, gather parts within the threshold of a row's or column's first
/// part into that row or column, and order each of those by the secondary key.
std::vector<size_t> orderSide( const std::vector<POSITIONAL_PART>& aParts, const std::vector<size_t>& aIndices,
                               POSITIONAL_ORDER aOrder, int aThreshold )
{
    std::vector<SORT_KEYS> keys;

    for( size_t index : aIndices )
        keys.push_back( makeKeys( aParts[index], index, aOrder ) );

    std::stable_sort( keys.begin(), keys.end(),
                      []( const SORT_KEYS& aLeft, const SORT_KEYS& aRight )
                      {
                          if( aLeft.primary != aRight.primary )
                              return aLeft.primary < aRight.primary;

                          return aLeft.index < aRight.index;
                      } );

    std::vector<size_t> ordered;

    for( size_t groupStart = 0; groupStart < keys.size(); )
    {
        size_t groupEnd = groupStart + 1;

        while( groupEnd < keys.size() && keys[groupEnd].primary - keys[groupStart].primary <= aThreshold )
            ++groupEnd;

        std::stable_sort( keys.begin() + groupStart, keys.begin() + groupEnd,
                          []( const SORT_KEYS& aLeft, const SORT_KEYS& aRight )
                          {
                              if( aLeft.secondary != aRight.secondary )
                                  return aLeft.secondary < aRight.secondary;

                              if( aLeft.primary != aRight.primary )
                                  return aLeft.primary < aRight.primary;

                              return aLeft.index < aRight.index;
                          } );

        for( size_t ii = groupStart; ii < groupEnd; ++ii )
            ordered.push_back( keys[ii].index );

        groupStart = groupEnd;
    }

    return ordered;
}
} // namespace


std::vector<POSITIONAL_CHANGE> ComputePositionalReannotation( const std::vector<POSITIONAL_PART>&  aParts,
                                                              const POSITIONAL_REANNOTATE_OPTIONS& aOptions )
{
    // A part is held when it must keep its designator whatever else happens: locked and protected
    auto isHeld = [&]( const POSITIONAL_PART& aPart )
    {
        return aOptions.isProtectingLocked && aPart.isLocked;
    };

    auto isRepresentative = [&]( size_t aIndex )
    {
        return !aParts[aIndex].isShared || aParts[aIndex].representative == aIndex;
    };

    // Copies on reused sheets share one base, so any copy in scope renumbers all of them and a held copy holds the
    // whole group
    std::set<size_t> scopedGroups;
    std::set<size_t> heldGroups;

    for( size_t index = 0; index < aParts.size(); ++index )
    {
        const POSITIONAL_PART& part = aParts[index];

        if( !part.isShared || !isRenumberable( part.reference ) )
            continue;

        if( isHeld( part ) )
            heldGroups.insert( part.representative );
        else if( isInScope( part, aOptions.scope ) && !part.hasUnknownSuffix )
            scopedGroups.insert( part.representative );
    }

    std::vector<bool>   isUpdated( aParts.size(), false );
    std::vector<size_t> topParts;
    std::vector<size_t> bottomParts;

    for( size_t index = 0; index < aParts.size(); ++index )
    {
        const POSITIONAL_PART& part = aParts[index];

        if( !isRenumberable( part.reference ) || part.hasUnknownSuffix )
            continue;

        if( part.isShared )
            isUpdated[index] = !heldGroups.count( part.representative ) && scopedGroups.count( part.representative );
        else
            isUpdated[index] = isInScope( part, aOptions.scope ) && !isHeld( part );
    }

    // Designators nothing else may take: the numbers of the parts that keep theirs, and those designators whole. A
    // suffix that ends in a digit makes R1 with suffix 2 read as R12, so suffixed and bare ones are compared whole.
    std::map<wxString, std::set<long>> reservedNumbers;
    std::set<wxString>                 takenReferences;
    std::set<wxString>                 suffixedReferences;

    for( size_t index = 0; index < aParts.size(); ++index )
    {
        const POSITIONAL_PART& part = aParts[index];

        if( isUpdated[index] || !isRenumberable( part.reference ) )
            continue;

        takenReferences.insert( part.reference );

        if( !part.suffix.IsEmpty() || part.hasUnknownSuffix )
            suffixedReferences.insert( part.reference );

        // The digits after the prefix, whatever follows them
        size_t firstDigit = part.reference.find_first_of( wxS( "0123456789" ) );
        long   number = -1;

        if( firstDigit != wxString::npos
            && part.reference
                       .Mid( firstDigit,
                             part.reference.find_first_not_of( wxS( "0123456789" ), firstDigit ) - firstDigit )
                       .ToLong( &number, 10 ) )
        {
            reservedNumbers[PositionalReannotatePrefix( part.reference )].insert( number );
        }
    }

    // Only a group's representative is placed in the order: the other copies follow it
    for( size_t index = 0; index < aParts.size(); ++index )
    {
        if( !isUpdated[index] || !isRepresentative( index ) )
            continue;

        ( aParts[index].isTop ? topParts : bottomParts ).push_back( index );
    }

    std::vector<size_t> processing;

    // Name from Position needs no order: each part is named for where it is
    if( aOptions.order == POSITIONAL_ORDER::NAME_FROM_POSITION )
    {
        processing = topParts;
        processing.insert( processing.end(), bottomParts.begin(), bottomParts.end() );
    }
    else
    {
        processing = orderSide( aParts, topParts, aOptions.order, aOptions.comparisonThreshold );

        for( size_t index : orderSide( aParts, bottomParts, aOptions.order, aOptions.comparisonThreshold ) )
            processing.push_back( index );
    }

    std::map<wxString, long>       nextNumber;
    std::vector<POSITIONAL_CHANGE> changes;
    std::map<size_t, wxString>     newBases; // by representative

    for( size_t index : processing )
    {
        const POSITIONAL_PART& part = aParts[index];
        wxString               prefix = PositionalReannotatePrefix( part.reference );
        wxString               base;

        if( aOptions.order == POSITIONAL_ORDER::NAME_FROM_POSITION )
        {
            // The origin is the lower left of the board outline, as in Altium; Y counts up from there
            long long step = std::max( 1, aOptions.nameStep );
            long long columnCount = std::llround( double( part.position.x - aOptions.lowerLeft.x ) / double( step ) );
            long long rowCount = std::llround( double( aOptions.lowerLeft.y - part.position.y ) / double( step ) );

            base = wxString::Format( wxS( "%s%03lld_%03lld" ), prefix, std::max( 0LL, columnCount ),
                                     std::max( 0LL, rowCount ) );
        }
        else
        {
            auto next = nextNumber.find( prefix );

            if( next == nextNumber.end() )
            {
                auto override = aOptions.startIndexByPrefix.find( prefix );
                long start = override != aOptions.startIndexByPrefix.end() ? override->second : aOptions.startIndex;
                next = nextNumber.emplace( prefix, start ).first;
            }

            // The suffixes this number will carry: every copy's, for a group
            std::vector<wxString> suffixes = { part.suffix };

            if( part.isShared )
            {
                suffixes.clear();

                for( size_t member = 0; member < aParts.size(); ++member )
                {
                    if( aParts[member].isShared && aParts[member].representative == index && isUpdated[member] )
                        suffixes.push_back( aParts[member].suffix );
                }
            }

            auto isTaken = [&]( long aNumber )
            {
                if( reservedNumbers[prefix].count( aNumber ) )
                    return true;

                for( const wxString& suffix : suffixes )
                {
                    wxString candidate = wxString::Format( wxS( "%s%ld" ), prefix, aNumber ) + suffix;

                    if( ( suffix.IsEmpty() ? suffixedReferences : takenReferences ).count( candidate ) )
                        return true;
                }

                return false;
            };

            while( isTaken( next->second ) )
                ++next->second;

            base = wxString::Format( wxS( "%s%ld" ), prefix, next->second );
            ++next->second;

            for( const wxString& suffix : suffixes )
            {
                takenReferences.insert( base + suffix );

                if( !suffix.IsEmpty() )
                    suffixedReferences.insert( base + suffix );
            }
        }

        newBases[index] = base;
    }

    // Report the changes in processing order, the copies of a group right after their representative
    for( size_t index : processing )
    {
        for( size_t member = 0; member < aParts.size(); ++member )
        {
            bool isFollower = aParts[member].isShared && member != index && aParts[member].representative == index
                              && isUpdated[member];

            if( member != index && !isFollower )
                continue;

            wxString newReference = newBases[index] + aParts[member].suffix;

            if( newReference != aParts[member].reference )
                changes.push_back( { member, aParts[member].reference, newReference } );
        }
    }

    return changes;
}


wxString PositionalReannotateRecordFileName( const wxString& aBoardName, const wxDateTime& aTime )
{
    int hour = aTime.GetHour();
    int hourOnClock = hour % 12 == 0 ? 12 : hour % 12;

    return wxString::Format( wxS( "%s %02d-%02d-%04d %02d-%02d-%02d %s.WAS" ), aBoardName, (int) aTime.GetMonth() + 1,
                             (int) aTime.GetDay(), (int) aTime.GetYear(), hourOnClock, (int) aTime.GetMinute(),
                             (int) aTime.GetSecond(), hour < 12 ? wxS( "AM" ) : wxS( "PM" ) );
}


std::string PositionalReannotateRecordText( const std::vector<POSITIONAL_CHANGE>& aChanges )
{
    std::vector<const POSITIONAL_CHANGE*> sorted;

    for( const POSITIONAL_CHANGE& change : aChanges )
        sorted.push_back( &change );

    // Grouped by the old prefix, in the order of the old numbers within each group
    std::stable_sort( sorted.begin(), sorted.end(),
                      []( const POSITIONAL_CHANGE* aLeft, const POSITIONAL_CHANGE* aRight )
                      {
                          int byPrefix = PositionalReannotatePrefix( aLeft->oldReference )
                                                 .Cmp( PositionalReannotatePrefix( aRight->oldReference ) );

                          if( byPrefix != 0 )
                              return byPrefix < 0;

                          return StrNumCmp( aLeft->oldReference, aRight->oldReference ) < 0;
                      } );

    std::string text;

    for( const POSITIONAL_CHANGE* change : sorted )
    {
        text += change->oldReference.ToStdString();
        text += ' ';
        text += change->newReference.ToStdString();
        text += "\r\n";
    }

    return text;
}


wxString WritePositionalReannotateRecord( const wxString& aDirectory, const wxString& aBoardName,
                                          const wxDateTime& aTime, const std::vector<POSITIONAL_CHANGE>& aChanges )
{
    wxDateTime time = aTime;

    // Never overwrite a record: a run in the same second as an earlier one takes the next free second
    for( int attempt = 0; attempt < 3600; ++attempt, time += wxTimeSpan::Seconds( 1 ) )
    {
        wxFileName path( aDirectory, PositionalReannotateRecordFileName( aBoardName, time ) );

        if( path.FileExists() )
            continue;

        wxFFile     file( path.GetFullPath(), wxS( "wb" ) );
        std::string text = PositionalReannotateRecordText( aChanges );

        if( !file.IsOpened() || file.Write( text.data(), text.size() ) != text.size() )
            return wxEmptyString;

        return path.GetFullPath();
    }

    return wxEmptyString;
}


std::vector<POSITIONAL_PART> CollectPositionalParts( const BOARD& aBoard, const std::set<const FOOTPRINT*>& aSelected,
                                                     const std::map<KIID, FOOTPRINT_REF_SPLIT>& aSplits )
{
    std::vector<POSITIONAL_PART> parts;
    std::map<KIID, size_t>       indexOf;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
        indexOf[footprint->m_Uuid] = indexOf.size();

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
    {
        POSITIONAL_PART part;

        part.reference = footprint->GetReference();
        part.position = footprint->GetPosition();
        part.isTop = !footprint->IsFlipped();
        part.isLocked = footprint->IsLocked();
        part.isSelected = aSelected.count( footprint ) > 0;
        part.representative = parts.size();

        if( auto split = aSplits.find( footprint->m_Uuid ); split != aSplits.end() )
        {
            part.suffix = split->second.Suffix;
            part.isShared = split->second.Shared;
            part.hasUnknownSuffix = split->second.Unknown;

            if( auto representative = indexOf.find( split->second.Representative ); representative != indexOf.end() )
                part.representative = representative->second;
        }

        parts.push_back( part );
    }

    return parts;
}


VECTOR2I PositionalReannotateLowerLeft( const BOARD& aBoard )
{
    // Altium numbers Name from Position from the lower left corner of the board outline, so measure from there
    BOX2I outline = aBoard.GetBoardEdgesBoundingBox();

    if( outline.GetWidth() == 0 && outline.GetHeight() == 0 )
        outline = aBoard.ComputeBoundingBox( false );

    return VECTOR2I( outline.GetLeft(), outline.GetBottom() );
}


void ApplyPositionalReannotation( const BOARD& aBoard, const std::vector<POSITIONAL_CHANGE>& aChanges, COMMIT& aCommit )
{
    const FOOTPRINTS& footprints = aBoard.Footprints();

    // Parts are indexed in board order, as CollectPositionalParts() lists them
    for( const POSITIONAL_CHANGE& change : aChanges )
    {
        FOOTPRINT* footprint = footprints[change.partIndex];

        aCommit.Modify( footprint );
        footprint->SetReference( change.newReference );
    }
}

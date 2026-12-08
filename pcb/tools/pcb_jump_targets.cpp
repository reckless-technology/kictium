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

#include "pcb_jump_targets.h"

#include <algorithm>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <string_utils.h>


FOOTPRINT* FindFootprintByDesignator( const BOARD& aBoard, const wxString& aDesignator )
{
    const wxString wanted = aDesignator.Strip( wxString::both );

    if( wanted.IsEmpty() )
        return nullptr;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( footprint->GetReference().CmpNoCase( wanted ) == 0 )
            return footprint;
    }

    return nullptr;
}


PAD* FindPadOnNet( const BOARD& aBoard, const wxString& aNetName )
{
    const wxString wanted = aNetName.Strip( wxString::both );

    if( wanted.IsEmpty() )
        return nullptr;

    // The board's own order is an accident of how it was loaded, so the pad is chosen by designator in natural order,
    // then by pad number
    auto isBefore = []( const PAD* aLeft, const PAD* aRight )
    {
        if( !aRight )
            return true;

        const int designators = StrNumCmp( aLeft->GetParentFootprint()->GetReference(),
                                           aRight->GetParentFootprint()->GetReference(), CMP_T::IGNORE_CASE );

        if( designators != 0 )
            return designators < 0;

        return StrNumCmp( aLeft->GetNumber(), aRight->GetNumber(), CMP_T::IGNORE_CASE ) < 0;
    };

    PAD* exactMatch = nullptr;
    PAD* caseInsensitiveMatch = nullptr;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            const wxString netName = pad->GetNetname();

            if( netName == wanted )
            {
                if( !exactMatch || isBefore( pad, exactMatch ) )
                    exactMatch = pad;
            }
            else if( netName.CmpNoCase( wanted ) == 0 )
            {
                if( !caseInsensitiveMatch || isBefore( pad, caseInsensitiveMatch ) )
                    caseInsensitiveMatch = pad;
            }
        }
    }

    return exactMatch ? exactMatch : caseInsensitiveMatch;
}


std::vector<JUMP_PAD_REFERENCE> SplitPadReference( const wxString& aText )
{
    std::vector<JUMP_PAD_REFERENCE> splits;
    const wxString                  text = aText.Strip( wxString::both );

    for( size_t position = text.length(); position > 0; --position )
    {
        if( text[position - 1] != '-' )
            continue;

        const wxString designator = text.Left( position - 1 ).Strip( wxString::both );
        const wxString padNumber = text.Mid( position ).Strip( wxString::both );

        if( !designator.IsEmpty() && !padNumber.IsEmpty() )
            splits.push_back( { designator, padNumber } );
    }

    return splits;
}


PAD* FindPadByReference( const BOARD& aBoard, const wxString& aText )
{
    for( const JUMP_PAD_REFERENCE& split : SplitPadReference( aText ) )
    {
        FOOTPRINT* footprint = FindFootprintByDesignator( aBoard, split.m_designator );

        if( !footprint )
            continue;

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->GetNumber().CmpNoCase( split.m_padNumber ) == 0 )
                return pad;
        }
    }

    return nullptr;
}


bool MatchesJumpFilter( const wxString& aText, const wxString& aPattern )
{
    wxString pattern = aPattern.Strip( wxString::both ).Lower();

    if( pattern.IsEmpty() )
        return true;

    if( pattern.find_first_of( wxS( "*?" ) ) == wxString::npos )
        pattern = wxS( "*" ) + pattern + wxS( "*" );

    return aText.Lower().Matches( pattern );
}


std::vector<JUMP_COMPONENT_ROW> ComponentRows( const BOARD& aBoard, const wxString& aFilter )
{
    std::vector<JUMP_COMPONENT_ROW> rows;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        JUMP_COMPONENT_ROW row;

        row.m_footprint = footprint;
        row.m_text = footprint->GetReference();

        if( !footprint->GetValue().IsEmpty() )
            row.m_text += wxS( " (" ) + footprint->GetValue() + wxS( ")" );

        const bool isKept = MatchesJumpFilter( footprint->GetReference(), aFilter )
                            || MatchesJumpFilter( footprint->GetValue(), aFilter )
                            || MatchesJumpFilter( row.m_text, aFilter );

        if( isKept )
            rows.push_back( row );
    }

    std::stable_sort( rows.begin(), rows.end(),
                      []( const JUMP_COMPONENT_ROW& aLeft, const JUMP_COMPONENT_ROW& aRight )
                      {
                          return StrNumCmp( aLeft.m_footprint->GetReference(), aRight.m_footprint->GetReference(),
                                            CMP_T::IGNORE_CASE )
                                 < 0;
                      } );

    return rows;
}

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
#include "update_from_libraries_model.h"

#include <algorithm>

#include <wx/intl.h>

#include <board.h>
#include <footprint.h>
#include <layer_utils.h>
#include <lib_id.h>
#include <pcb_track.h>
#include <string_utils.h>
#include <zone.h>


std::vector<UPDATE_FROM_LIBRARIES_ROW> CompareBoardWithLibraries( BOARD& aBoard, const FOOTPRINT_DIFF_LAYERS& aLayers,
                                                                  const LIBRARY_FOOTPRINT_READER& aReadFootprint,
                                                                  const LIBRARY_PATH_READER&      aReadPath,
                                                                  UNITS_PROVIDER&                 aUnits )
{
    std::vector<UPDATE_FROM_LIBRARIES_ROW> rows;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        const LIB_ID& id = footprint->GetFPID();

        // A footprint drawn on the board alone has no library to compare against
        if( !id.IsValid() || id.GetLibNickname().empty() )
            continue;

        UPDATE_FROM_LIBRARIES_ROW row{ footprint,
                                       footprint->GetReference(),
                                       id.GetUniStringLibItemName(),
                                       id.GetUniStringLibItemName(),
                                       aReadPath( id.GetUniStringLibNickname() ),
                                       false,
                                       false,
                                       FOOTPRINT_LIBRARY_DIFF(),
                                       nullptr };

        std::unique_ptr<FOOTPRINT> library = aReadFootprint( id );

        if( library )
        {
            row.m_isFound = true;
            row.m_diff = DiffFootprintWithLibrary( *footprint, *library, aLayers, aUnits );
            row.m_library = std::move( library );
        }
        else
        {
            // Nothing to pair with: every primitive of the board's copy is its own. Unparented, so that it changes
            // nothing on the board as it goes
            FOOTPRINT empty( nullptr );
            row.m_diff = DiffFootprintWithLibrary( *footprint, empty, aLayers, aUnits );
        }

        row.m_isUpdate = !row.IsMatch();
        rows.push_back( std::move( row ) );
    }

    std::sort( rows.begin(), rows.end(),
               []( const UPDATE_FROM_LIBRARIES_ROW& aLeft, const UPDATE_FROM_LIBRARIES_ROW& aRight )
               {
                   return StrNumCmp( aLeft.m_designator, aRight.m_designator, CMP_T::IGNORE_CASE ) < 0;
               } );

    return rows;
}


wxString PartsListTitle( const std::vector<UPDATE_FROM_LIBRARIES_ROW>& aRows )
{
    long mismatches = std::count_if( aRows.begin(), aRows.end(),
                                     []( const UPDATE_FROM_LIBRARIES_ROW& aRow )
                                     {
                                         return !aRow.IsMatch();
                                     } );

    return wxString::Format( _( "Parts List (%ld Components Footprints do not match their Library Footprints.)" ),
                             mismatches );
}


wxString ShortenLibraryPath( const wxString& aPath )
{
    // Worked on the text, not through wxFileName, so the path keeps its own separators: library tables write / on
    // every platform, and the list shows the path as the table has it
    auto isSeparator = []( wxUniChar aCharacter )
    {
        return aCharacter == '/' || aCharacter == '\\';
    };

    // The root: the leading separators, or a drive and the separator after it
    size_t rootEnd = 0;

    while( rootEnd < aPath.length() && isSeparator( aPath[rootEnd] ) )
        ++rootEnd;

    if( rootEnd == 0 && aPath.length() > 2 && aPath[1] == ':' && isSeparator( aPath[2] ) )
        rootEnd = 3;

    // The library's name and the folder holding it, each after its own separator
    size_t nameStart = aPath.length();

    while( nameStart > rootEnd && !isSeparator( aPath[nameStart - 1] ) )
        --nameStart;

    if( nameStart <= rootEnd )
        return aPath;

    size_t folderStart = nameStart - 1;

    while( folderStart > rootEnd && !isSeparator( aPath[folderStart - 1] ) )
        --folderStart;

    // Short enough already: the library's folder and the library
    if( folderStart <= rootEnd )
        return aPath;

    wxUniChar separator = aPath[folderStart - 1];
    return aPath.Left( rootEnd ) + wxS( "..." ) + separator + aPath.Mid( folderStart );
}


LSET UsedBoardLayers( const BOARD& aBoard )
{
    LSET used;

    for( const FOOTPRINT* footprint : aBoard.Footprints() )
        used |= LAYER_UTILS::GetAllFootprintLayers( *footprint );

    for( const BOARD_ITEM* item : aBoard.Drawings() )
        used |= item->GetLayerSet();

    for( const PCB_TRACK* track : aBoard.Tracks() )
        used |= track->GetLayerSet();

    for( const ZONE* zone : aBoard.Zones() )
        used |= zone->GetLayerSet();

    // A through-hole pad's "*.Cu" stands for every copper layer; only the board's own count
    return used & aBoard.GetEnabledLayers();
}

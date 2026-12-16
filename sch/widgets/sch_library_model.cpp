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
#include "sch_library_model.h"

#include <algorithm>

#include <wx/filename.h>
#include <wx/intl.h>

#include <lib_symbol.h>
#include <string_utils.h>
#include <wildcards_and_files_ext.h>


SCH_LIBRARY_SYMBOL_ROW SchLibrarySymbolRow( const LIB_SYMBOL& aSymbol )
{
    SCH_LIBRARY_SYMBOL_ROW row;

    row.m_designItemId = aSymbol.GetName();
    row.m_description = aSymbol.GetDescription();
    row.m_description.Replace( wxS( "\r\n" ), wxS( " " ) );
    row.m_description.Replace( wxS( "\n" ), wxS( " " ) );
    row.m_description.Replace( wxS( "\r" ), wxS( " " ) );
    return row;
}


std::vector<SCH_LIBRARY_SYMBOL_ROW> SchLibrarySymbolRows( const std::vector<const LIB_SYMBOL*>& aSymbols )
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> rows;

    for( const LIB_SYMBOL* symbol : aSymbols )
    {
        if( symbol )
            rows.push_back( SchLibrarySymbolRow( *symbol ) );
    }

    std::stable_sort( rows.begin(), rows.end(),
                      []( const SCH_LIBRARY_SYMBOL_ROW& aLeft, const SCH_LIBRARY_SYMBOL_ROW& aRight )
                      {
                          return StrNumCmp( aLeft.m_designItemId, aRight.m_designItemId, CMP_T::IGNORE_CASE ) < 0;
                      } );

    return rows;
}


std::vector<wxString> SchLibrarySymbolColumns()
{
    return { _( "Design Item ID" ), _( "Description" ) };
}


void SortSchLibraryRows( std::vector<SCH_LIBRARY_SYMBOL_ROW>& aRows, SCH_LIBRARY_COLUMN aColumn, bool aIsAscending )
{
    auto text = [aColumn]( const SCH_LIBRARY_SYMBOL_ROW& aRow ) -> const wxString&
    {
        return aColumn == SCH_LIBRARY_COLUMN::DESCRIPTION ? aRow.m_description : aRow.m_designItemId;
    };

    std::stable_sort( aRows.begin(), aRows.end(),
                      [&]( const SCH_LIBRARY_SYMBOL_ROW& aLeft, const SCH_LIBRARY_SYMBOL_ROW& aRight )
                      {
                          int order = StrNumCmp( text( aLeft ), text( aRight ), CMP_T::IGNORE_CASE );

                          if( order == 0 )
                          {
                              order = StrNumCmp( aLeft.m_designItemId, aRight.m_designItemId, CMP_T::IGNORE_CASE );
                          }

                          return aIsAscending ? order < 0 : order > 0;
                      } );
}


bool SchLibraryRowMatchesMask( const SCH_LIBRARY_SYMBOL_ROW& aRow, const wxString& aMask )
{
    wxString mask = aMask;
    mask.Trim().Trim( false );

    if( mask.IsEmpty() || mask == wxS( "*" ) )
        return true;

    wxString name = aRow.m_designItemId.Lower();
    mask.MakeLower();

    if( mask.find_first_of( wxS( "*?" ) ) != wxString::npos )
        return name.Matches( mask );

    return name.Contains( mask );
}


std::vector<SCH_LIBRARY_SYMBOL_ROW> FilterSchLibraryRows( const std::vector<SCH_LIBRARY_SYMBOL_ROW>& aRows,
                                                          const wxString&                            aMask )
{
    std::vector<SCH_LIBRARY_SYMBOL_ROW> shown;

    for( const SCH_LIBRARY_SYMBOL_ROW& row : aRows )
    {
        if( SchLibraryRowMatchesMask( row, aMask ) )
            shown.push_back( row );
    }

    return shown;
}


wxString SchLibraryDeletePrompt( const wxString& aSymbolName, const wxString& aLibraryNickname )
{
    return wxString::Format( _( "Delete component [%s] from library %s?" ), aSymbolName, aLibraryNickname );
}


wxString SchLibraryPlaceSchematic( const wxString& aProjectFullName, bool aIsNullProject )
{
    if( aIsNullProject || aProjectFullName.IsEmpty() )
        return wxEmptyString;

    wxFileName schematic( aProjectFullName );
    schematic.SetExt( FILEEXT::KiCadSchematicFileExtension );
    return schematic.GetFullPath();
}

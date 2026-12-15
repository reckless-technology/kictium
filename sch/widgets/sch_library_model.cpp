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

#include <wx/intl.h>

#include <lib_symbol.h>
#include <string_utils.h>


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

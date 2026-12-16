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
#include "destination_library.h"

#include <algorithm>

#include <wx/intl.h>


std::vector<DESTINATION_LIBRARY>
DestinationLibraries( const std::vector<wxString>& aLibraries, const wxString& aSourceLibrary,
                      const std::function<bool( const wxString& aLibrary )>&     aIsReadOnly,
                      const std::function<wxString( const wxString& aLibrary )>& aPathOf )
{
    std::vector<DESTINATION_LIBRARY> destinations;

    for( const wxString& library : aLibraries )
    {
        if( library == aSourceLibrary || aIsReadOnly( library ) )
            continue;

        destinations.push_back( DESTINATION_LIBRARY{ library, aPathOf( library ) } );
    }

    std::sort( destinations.begin(), destinations.end(),
               []( const DESTINATION_LIBRARY& aLeft, const DESTINATION_LIBRARY& aRight )
               {
                   return aLeft.m_name.CmpNoCase( aRight.m_name ) < 0;
               } );

    return destinations;
}


wxString MoveComponentPrompt( const wxString& aSymbolName, const wxString& aSourceLibrary,
                              const wxString& aDestinationLibrary, bool aIsDestinationModified )
{
    wxString prompt =
            wxString::Format( _( "Move component [%s] from library %s to library %s?\n\n"
                                 "%s is saved with the component, and the component is then removed from "
                                 "%s, which is left to be saved." ),
                              aSymbolName, aSourceLibrary, aDestinationLibrary, aDestinationLibrary, aSourceLibrary );

    if( aIsDestinationModified )
    {
        prompt += wxS( "\n\n" );
        prompt += wxString::Format( _( "Library %s has unsaved changes, which will be saved with it." ),
                                    aDestinationLibrary );
    }

    return prompt;
}

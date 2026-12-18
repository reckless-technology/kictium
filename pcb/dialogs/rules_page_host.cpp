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

#include "rules_page_host.h"

#include <bitmaps.h>
#include <widgets/field_warning_icon.h>
#include <wx/window.h>


RULES_PAGE_HOST* RULES_PAGE_HOST::Find( wxWindow* aWindow )
{
    for( wxWindow* window = aWindow; window; window = window->GetParent() )
    {
        if( RULES_PAGE_HOST* host = dynamic_cast<RULES_PAGE_HOST*>( window ) )
            return host;
    }

    return nullptr;
}


void RULES_PAGE_HOST::LinkToKind( wxWindow* aField, DRC_RULE_KIND_ID aKind, int aSlot )
{
    // The link is a sibling of the field rather than a child, so it works whether or not the
    // field itself is live
    FIELD_WARNING_ICON* link = new FIELD_WARNING_ICON( aField, BITMAPS::small_new_window, aSlot );

    // Named as the host's tree names it, so the page the text names is the page the click shows
    link->SetWarning(
            wxString::Format( _( "Also on the %s page. Click to open it." ), DRC_RULE_KINDS::Get( aKind ).GetName() ) );
    link->SetCursor( wxCURSOR_HAND );
    link->Bind( wxEVT_LEFT_DOWN,
                [aField, aKind]( wxMouseEvent& )
                {
                    if( RULES_PAGE_HOST* host = Find( aField ) )
                        host->ShowKind( aKind );
                } );
}

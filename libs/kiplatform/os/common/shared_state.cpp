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

#include <kiplatform/shared_state.h>

#include <wx/sysopt.h>


void KIPLATFORM::SHARED_STATE::Set( const wxString& aName, const wxString& aValue )
{
    wxSystemOptions::SetOption( aName, aValue );
}


wxString KIPLATFORM::SHARED_STATE::Get( const wxString& aName )
{
    return wxSystemOptions::GetOption( aName );
}

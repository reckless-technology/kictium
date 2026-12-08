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

#pragma once

#include <string>
#include <string_view>
#include <utility>

/**
 * Give an action or tool name saved under an editor's earlier name as the name it has now (#457): a name that begins
 * "pcbnew.", "eeschema.", "gerbview.", "cvpcb." or "plEditor." begins "pcb.", "sch.", "gbr.", "fp." or "dws." instead,
 * so that "pcbnew.InteractiveRouter.SingleTrack" in a hotkey file or a toolbar setting finds the action
 * "pcb.InteractiveRouter.SingleTrack". Any other name is returned as it is.
 *
 * Inline in a header because both the shared kicommon library (toolbar settings) and the common library (hotkeys, the
 * action manager) call it, and kicommon must not depend on common.
 */
inline std::string MigrateActionName( const std::string& aActionName )
{
    // The editors' action and tool names began with the names of their programs until the programs and their source
    // directories took the short names (#450, #457)
    static const std::pair<std::string_view, std::string_view> renamedPrefixes[] = {
        { "pcbnew.", "pcb." }, { "eeschema.", "sch." }, { "gerbview.", "gbr." },
        { "cvpcb.", "fp." },   { "plEditor.", "dws." },
    };

    for( const auto& [oldPrefix, newPrefix] : renamedPrefixes )
    {
        if( aActionName.compare( 0, oldPrefix.size(), oldPrefix ) == 0 )
            return std::string( newPrefix ) + aActionName.substr( oldPrefix.size() );
    }

    return aActionName;
}

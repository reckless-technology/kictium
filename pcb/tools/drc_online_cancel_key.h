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

#include <wx/defs.h>

/**
 * Whether a key press cancels the on-line check's run in flight, apart from the box's drawn Cancel (#494).
 *
 * Escape cancels on every platform.  Command-period cancels on macOS, where it is the standard way to stop an
 * operation: wx reports the Command key as wxMOD_CONTROL (the Control key itself is wxMOD_RAW_CONTROL there), so the
 * modifiers must be exactly wxMOD_CONTROL.  Control-period on another platform is not a cancel, nor is a period with
 * any other modifier.
 *
 * @param aKeyCode is wxKeyEvent::GetKeyCode()
 * @param aUnicodeKey is wxKeyEvent::GetUnicodeKey(), which is WXK_NONE for a key with no character
 * @param aModifiers is wxKeyEvent::GetModifiers()
 * @param aIsMacintosh is true on macOS; a parameter so that every platform can test both answers
 */
inline bool IsOnlineDrcCancelKey( int aKeyCode, int aUnicodeKey, int aModifiers, bool aIsMacintosh )
{
    if( aKeyCode == WXK_ESCAPE )
        return true;

    return aIsMacintosh && aModifiers == wxMOD_CONTROL && ( aKeyCode == '.' || aUnicodeKey == '.' );
}

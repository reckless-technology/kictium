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
 * Whether a wx key event cancels the on-line check's run in flight, apart from the box's drawn Cancel: Escape, on every
 * platform.
 *
 * Command-period, the macOS way to stop an operation, is not a wx key event there.  AppKit makes it the cancel: action
 * before any key-down reaches the window, and wxWidgets drops an action that does not come from a key-down it is
 * handling, so no event filter ever sees a period with wxMOD_CONTROL (traced with WXTRACE=keyevent, #494).  It is
 * caught by KIPLATFORM::UI::AddCommandPeriodMonitor() instead, and this function does not claim it.
 * @param aKeyCode is wxKeyEvent::GetKeyCode()
 */
inline bool IsOnlineDrcCancelKey( int aKeyCode )
{
    return aKeyCode == WXK_ESCAPE;
}

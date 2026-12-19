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

#include <tools/pointer_snap_event.h>

#include <tool/actions.h>
#include <tool/tool_event.h>
#include <view/view_controls.h>
#include <tools/pcb_actions.h>


bool IsPointerSnapEvent( const TOOL_EVENT& aEvent )
{
    return aEvent.IsMouseAction() || aEvent.IsAction( &ACTIONS::cursorClick )
           || aEvent.IsAction( &ACTIONS::cursorDblClick ) || aEvent.IsAction( &ACTIONS::refreshPreview )
           || aEvent.IsAction( &PCB_ACTIONS::closeOutline );
}


bool POINTER_SNAP::DoesSnap( const TOOL_EVENT& aEvent ) const
{
    return IsPointerSnapEvent( aEvent ) && ( m_doesRefreshPreviewSnap || !aEvent.IsAction( &ACTIONS::refreshPreview ) );
}


VECTOR2I POINTER_SNAP::Follow( const TOOL_EVENT& aEvent, KIGFX::VIEW_CONTROLS& aControls,
                               const std::function<VECTOR2I()>& aResolve )
{
    if( DoesSnap( aEvent ) )
    {
        m_lastSnappedPosition = aResolve();
        aControls.ForceCursorPosition( true, *m_lastSnappedPosition );
    }

    return m_lastSnappedPosition ? *m_lastSnappedPosition : VECTOR2I( aControls.GetMousePosition() );
}

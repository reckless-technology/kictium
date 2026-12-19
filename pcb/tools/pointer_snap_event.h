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

#ifndef POINTER_SNAP_EVENT_H
#define POINTER_SNAP_EVENT_H

#include <functional>
#include <optional>

#include <math/vector2d.h>

class TOOL_EVENT;

namespace KIGFX
{
class VIEW_CONTROLS;
}

/**
 * Whether a tool that places points should snap the cursor, and so show its snap guides, for an event.
 *
 * Only an event that stands for the pointer decides what is hovered: the pointer's own (motion, clicks, drags) and the
 * actions that stand for a click at it. Every other event a tool is sent has no say, though it carries a position: the
 * pointer's, as it was when the event was made. After a pour is closed by Esc the tool is sent "cleared" and a ratsnest
 * action while the pointer still rests on the last corner, and snapping for them put the snap guides back through that
 * corner after they had been cleared, where they stayed after the pointer left (#788).
 */
bool IsPointerSnapEvent( const TOOL_EVENT& aEvent );


/**
 * Where a tool's cursor is, for a tool that places points and snaps them, one event after another.
 *
 * The cursor is snapped for the pointer's own events only (IsPointerSnapEvent) and forced to the snapped point. Every
 * other event is given the point snapped last, and nothing is snapped for it, so what a tool is sent as it finishes,
 * abandons or takes back an item (it carries the pointer's position as it was when it was made) puts back none of the
 * snap guides the tool has just cleared. Until the tool has snapped once, the other events see the pointer where it is,
 * unsnapped.
 */
class POINTER_SNAP
{
public:
    /**
     * @param aDoesRefreshPreviewSnap is whether the preview refresh action stands for the pointer too. It is posted
     *        from the tool's own code as well as after a rotate or a mirror, and a tool that is started again for
     *        each item (a chain of lines) posts it as the item is finished, with the pointer resting on the item's
     *        last point; snapping for it hovers that point and leaves its guides on the board when the pointer moves
     *        off. A tool that needs no snap there says false.
     */
    explicit POINTER_SNAP( bool aDoesRefreshPreviewSnap = true ) :
            m_doesRefreshPreviewSnap( aDoesRefreshPreviewSnap )
    {
    }

    /// Whether the cursor is snapped for this event
    bool DoesSnap( const TOOL_EVENT& aEvent ) const;

    /**
     * The point the cursor is at for an event.
     *
     * @param aEvent is the event the tool was sent.
     * @param aControls are the controls the snapped point is forced on, for a pointer event.
     * @param aResolve snaps the pointer, forcing nothing, and returns the clamped point; called for a pointer event
     *                 only.
     */
    VECTOR2I Follow( const TOOL_EVENT& aEvent, KIGFX::VIEW_CONTROLS& aControls,
                     const std::function<VECTOR2I()>& aResolve );

    /// The cursor has been put at a point other than a snapped one (a warp); events that do not snap see it there.
    void Remember( const VECTOR2I& aPosition ) { m_lastSnappedPosition = aPosition; }

private:
    bool                    m_doesRefreshPreviewSnap;
    std::optional<VECTOR2I> m_lastSnappedPosition;
};

#endif // POINTER_SNAP_EVENT_H

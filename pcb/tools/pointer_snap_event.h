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

class TOOL_EVENT;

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

#endif // POINTER_SNAP_EVENT_H

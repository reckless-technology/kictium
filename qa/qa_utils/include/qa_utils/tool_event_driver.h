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

#ifndef QA_UTILS_TOOL_EVENT_DRIVER_H
#define QA_UTILS_TOOL_EVENT_DRIVER_H

#include <string>

#include <math/vector2d.h>
#include <tool/tool_action.h>
#include <tool/tool_base.h>
#include <tool/tool_event.h>
#include <tool/tool_manager.h>

#include <wx/defs.h>

namespace KI_TEST
{
/**
 * Drives a tool through a TOOL_MANAGER as an editor does, with no frame (#947; the first piece of H8 in the review in
 * #767): a handler the tool starts with Go() runs in its own coroutine, waits in Wait() as a real tool's loop does,
 * and is sent events one at a time through TOOL_MANAGER::ProcessEvent().
 *
 * **What it owns:** the TOOL_MANAGER, with no model, view, view controls, settings or tool holder, and through it the
 * tools registered (the manager deletes them). Tools are reset with TOOL_BASE::RUN once registered, which sets their
 * transitions.
 *
 * **What a tool under it must do:** call Activate() before it waits, as an interactive tool's loop does. The manager
 * sends events only to the tools on its stack of active tools, so a handler that waits without it is never woken.
 *
 * **What a test must not do:** call anything of a frame. There is none: a tool under the driver must not call
 * getEditFrame(), getView() or getViewControls(), and the events it is sent are the ones a test can make without a
 * frame (the makers below). A tool that needs its frame needs a host interface it can be given instead, as
 * POUR_PLACEMENT_PAUSE's POUR_PAUSE_HOST is.
 *
 * Coroutines run on every platform (Windows' fibers included), so the driver does too, with no display.
 */
class TOOL_EVENT_DRIVER
{
public:
    TOOL_EVENT_DRIVER() { m_manager.SetEnvironment( nullptr, nullptr, nullptr, nullptr, nullptr ); }

    /// Register \a aTool, which the manager owns, and reset it so its transitions are set. @return \a aTool
    template <typename T>
    T* Register( T* aTool )
    {
        m_manager.RegisterTool( aTool );
        m_manager.ResetTools( TOOL_BASE::RUN );
        return aTool;
    }

    /// Send \a aEvent to the tools, as the editor's dispatcher would. @return true when a tool took it
    bool Send( const TOOL_EVENT& aEvent ) { return m_manager.ProcessEvent( aEvent ); }

    TOOL_MANAGER& Manager() { return m_manager; }

    /// The event that starts a test tool's handler (Go( handler, Start( name ) ))
    static TOOL_EVENT Start( const std::string& aName )
    {
        return TOOL_EVENT( TC_COMMAND, TA_ACTION, aName, AS_GLOBAL );
    }

    /// Esc's cancel, as the dispatcher makes it
    static TOOL_EVENT Escape() { return TOOL_EVENT( TC_COMMAND, TA_CANCEL_TOOL, WXK_ESCAPE ); }

    /// The cancel a right-click makes when right-click cancels (input.right_click_cancels)
    static TOOL_EVENT RightClickCancel()
    {
        return TOOL_EVENT( TC_COMMAND, TA_CANCEL_TOOL, TOOL_EVENT::CANCEL_FROM_RIGHT_CLICK );
    }

    /// The tool-cancel with no command id: what TOOL_MANAGER::DeactivateTool() sends, for a board reload or revert
    /// (ResetTools) and a document tab's switch away from the board
    static TOOL_EVENT ToolReset() { return TOOL_EVENT( TC_COMMAND, TA_CANCEL_TOOL ); }

    /// Another tool's activation
    static TOOL_EVENT Activation() { return TOOL_EVENT( TC_COMMAND, TA_ACTIVATE ); }

    /// A click of \a aButton at \a aPoint
    static TOOL_EVENT Click( const VECTOR2D& aPoint, int aButton = BUT_LEFT )
    {
        TOOL_EVENT event( TC_MOUSE, TA_MOUSE_CLICK, aButton );
        event.SetMousePosition( aPoint );
        return event;
    }

    /// A double click of \a aButton at \a aPoint
    static TOOL_EVENT DoubleClick( const VECTOR2D& aPoint, int aButton = BUT_LEFT )
    {
        TOOL_EVENT event( TC_MOUSE, TA_MOUSE_DBLCLICK, aButton );
        event.SetMousePosition( aPoint );
        return event;
    }

    /// The pointer moved to \a aPoint
    static TOOL_EVENT Motion( const VECTOR2D& aPoint )
    {
        TOOL_EVENT event( TC_MOUSE, TA_MOUSE_MOTION, BUT_NONE );
        event.SetMousePosition( aPoint );
        return event;
    }

    /// The event \a aAction makes, as when it is run
    static TOOL_EVENT Action( const TOOL_ACTION& aAction ) { return aAction.MakeEvent(); }

private:
    TOOL_MANAGER m_manager;
};
} // namespace KI_TEST

#endif // QA_UTILS_TOOL_EVENT_DRIVER_H

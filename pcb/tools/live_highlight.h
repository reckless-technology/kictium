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

#ifndef LIVE_HIGHLIGHT_H
#define LIVE_HIGHLIGHT_H

#include <cstdint>
#include <ctime>

#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/timer.h>

#include "live_highlight_ramp.h"
#include "live_net_outline.h"

class PCB_BASE_EDIT_FRAME;
class wxKeyEvent;
class wxMouseEvent;


/**
 * Altium's live net highlighting in the board editor (#222): hovering an object highlights its net, by default only
 * while Shift is held. The net is outlined in the outline color (LIVE_NET_OUTLINE) and everything else dims to 60 %,
 * ramping in over a quarter of a second and out over most of a second (LIVE_HIGHLIGHT_RAMP).
 *
 * It listens to the canvas, so it needs no tool. A timer runs only while a ramp does, and each tick changes the alpha of
 * the outline and the dim. A retained scene dims by a color its layers are composited with, so a tick there is a
 * composite and nothing more. The default OpenGL canvas has no such color, so a tick recolors its cached groups (the
 * vertex colors change in place and nothing is tessellated again). That costs in proportion to the board, so the ramp
 * watches its own timer: a tick that comes late while the interface thread used the processor means frames cost more
 * than a tick, and the ramp finishes at once instead of stalling the pointer for the length of it (the same cost as
 * one Ctrl+click highlight). A tick that comes late with the thread idle only waited for a processor (a busy machine),
 * and the ramp goes on: the level follows the clock, so the late frame shows where the ramp has got to.
 *
 * It is off while a tool has a command running (Altium's "Apply Highlight During Interactive Editing" is off) and
 * while a mouse button is down.
 */
class LIVE_HIGHLIGHT : public wxEvtHandler
{
public:
    /// One frame of a ramp, in milliseconds
    static constexpr int TICK_MILLISECONDS = 16;

    explicit LIVE_HIGHLIGHT( PCB_BASE_EDIT_FRAME* aFrame );
    ~LIVE_HIGHLIGHT() override;

    /// The net the highlight holds, ramping or not, or -1
    int GetNet() const { return m_outline.GetNet(); }

    /// The displayed level now, 0 to 1
    double GetLevel() const;

    /// True while the timer runs
    bool IsTimerRunning() const { return m_timer.IsRunning(); }

    /// The number of times the timer has fired since the editor opened, for the performance check
    int64_t GetTickCount() const { return m_tickCount; }

    /// The number of ramps that finished at once because frames were slow
    int64_t GetSnapCount() const { return m_snapCount; }

    LIVE_NET_OUTLINE& GetOutline() { return m_outline; }

    /// Decide again from the pointer and the keys as they are now, after a change of settings
    void Reevaluate();

    /// Read the Shift key again, since a canvas is not always sent the key up
    void OnIdle();

    /// Drop the highlight at once, for a board that was replaced
    void Reset();

private:
    void onMotion( wxMouseEvent& aEvent );
    void onMouseButton( wxMouseEvent& aEvent );
    void onLeave( wxMouseEvent& aEvent );
    void onKey( wxKeyEvent& aEvent );
    void onTimer( wxTimerEvent& aEvent );

    /// The net of the copper object at the pointer, or -1
    int netAtPointer() const;

    bool isWanted() const;
    void update();
    void pickNet( int aNetCode );
    void apply();

    PCB_BASE_EDIT_FRAME* m_frame;
    wxTimer              m_timer;
    LIVE_HIGHLIGHT_RAMP  m_ramp;
    LIVE_NET_OUTLINE     m_outline;
    wxPoint              m_pointer;
    bool                 m_isPointerInside = false;
    bool                 m_isShiftDown = false;
    bool                 m_isButtonDown = false;
    int                  m_pointedNet = -1;
    int64_t              m_tickCount = 0;
    int64_t              m_lastTickMilliseconds = 0;
    int64_t              m_lastTickProcessorMilliseconds = 0;
    int64_t              m_snapCount = 0;

    // The cost of the ramp that is running, logged under the trace mask KICAD_LIVE_HIGHLIGHT when it ends
    bool    m_wasAnimating = false;
    int64_t m_rampStartMilliseconds = 0;
    int64_t m_rampStartTicks = 0;
    int64_t m_rampStartFrames = 0;
    int64_t m_rampStartBusyMicroseconds = 0;
    clock_t m_rampStartProcessClock = 0;
    int64_t m_rampStartOutlineMicroseconds = 0;
    int64_t m_rampStartOutlineDraws = 0;
};

#endif // LIVE_HIGHLIGHT_H

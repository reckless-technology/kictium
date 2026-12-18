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

#include "live_highlight.h"

#include <algorithm>
#include <chrono>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#endif

#include <wx/event.h>
#include <wx/log.h>
#include <wx/utils.h>

#include <board.h>
#include <board_connected_item.h>
#include <gal/graphics_abstraction_layer.h>
#include <math/util.h>
#include <pcb_base_edit_frame.h>
#include <pcb_draw_panel_gal.h>
#include <pcb_painter.h>
#include <pcbnew_settings.h>
#include <view/view.h>


namespace
{
const wxChar* const traceLiveHighlight = wxT( "KICAD_LIVE_HIGHLIGHT" );


int64_t nowMilliseconds()
{
    using namespace std::chrono;

    return duration_cast<milliseconds>( steady_clock::now().time_since_epoch() ).count();
}


/// The processor time this thread has used so far, in milliseconds: not the wall time, which a busy machine inflates
int64_t processorMilliseconds()
{
#ifdef _WIN32
    FILETIME created, exited, kernel, user;

    if( !GetThreadTimes( GetCurrentThread(), &created, &exited, &kernel, &user ) )
        return 0;

    auto toTicks = []( const FILETIME& aTime )
    {
        return static_cast<int64_t>( ( static_cast<uint64_t>( aTime.dwHighDateTime ) << 32 ) | aTime.dwLowDateTime );
    };

    // In units of 100 ns
    return ( toTicks( kernel ) + toTicks( user ) ) / 10000;
#else
    timespec now;

    if( clock_gettime( CLOCK_THREAD_CPUTIME_ID, &now ) != 0 )
        return 0;

    return static_cast<int64_t>( now.tv_sec ) * 1000 + now.tv_nsec / 1000000;
#endif
}


/// How readily an object is the one meant when several lie under the pointer: a zone covers a lot, so it is last
int hitRank( const BOARD_CONNECTED_ITEM& aItem )
{
    switch( aItem.Type() )
    {
    case PCB_PAD_T:
    case PCB_VIA_T: return 3;
    case PCB_TRACE_T:
    case PCB_ARC_T: return 2;
    default: return 1;
    }
}
} // namespace


LIVE_HIGHLIGHT::LIVE_HIGHLIGHT( PCB_BASE_EDIT_FRAME* aFrame ) :
        m_frame( aFrame )
{
    m_timer.SetOwner( this );
    Bind( wxEVT_TIMER, &LIVE_HIGHLIGHT::onTimer, this, m_timer.GetId() );

    PCB_DRAW_PANEL_GAL* canvas = m_frame->GetCanvas();

    // The handlers leave every event for the canvas's own
    canvas->Bind( wxEVT_MOTION, &LIVE_HIGHLIGHT::onMotion, this );
    canvas->Bind( wxEVT_LEFT_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_LEFT_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_MIDDLE_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_MIDDLE_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_RIGHT_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_RIGHT_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Bind( wxEVT_LEAVE_WINDOW, &LIVE_HIGHLIGHT::onLeave, this );
    canvas->Bind( wxEVT_KEY_DOWN, &LIVE_HIGHLIGHT::onKey, this );
    canvas->Bind( wxEVT_KEY_UP, &LIVE_HIGHLIGHT::onKey, this );

    canvas->AddPersistentItem( &m_outline );
}


LIVE_HIGHLIGHT::~LIVE_HIGHLIGHT()
{
    m_timer.Stop();

    PCB_DRAW_PANEL_GAL* canvas = m_frame->GetCanvas();

    canvas->Unbind( wxEVT_MOTION, &LIVE_HIGHLIGHT::onMotion, this );
    canvas->Unbind( wxEVT_LEFT_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_LEFT_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_MIDDLE_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_MIDDLE_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_RIGHT_DOWN, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_RIGHT_UP, &LIVE_HIGHLIGHT::onMouseButton, this );
    canvas->Unbind( wxEVT_LEAVE_WINDOW, &LIVE_HIGHLIGHT::onLeave, this );
    canvas->Unbind( wxEVT_KEY_DOWN, &LIVE_HIGHLIGHT::onKey, this );
    canvas->Unbind( wxEVT_KEY_UP, &LIVE_HIGHLIGHT::onKey, this );
}


void LIVE_HIGHLIGHT::OnIdle()
{
    // A board that was replaced takes its objects with it
    if( m_outline.GetNet() >= 0 && m_outline.GetBoard() != m_frame->GetBoard() )
    {
        Reset();
        return;
    }

    PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();

    if( !m_isPointerInside || !settings || !settings->m_IsLiveHighlightOn || !settings->m_IsLiveHighlightShiftOnly )
        return;

    const bool isShiftDown = wxGetKeyState( WXK_SHIFT );

    if( isShiftDown != m_isShiftDown )
    {
        m_isShiftDown = isShiftDown;
        update();
    }
}


double LIVE_HIGHLIGHT::GetLevel() const
{
    return m_ramp.Level( nowMilliseconds() );
}


bool LIVE_HIGHLIGHT::isWanted() const
{
    PCB_VIEWERS_SETTINGS_BASE* settings = m_frame->GetViewerSettingsBase();

    if( !settings || !settings->m_IsLiveHighlightOn || m_frame->IsClosing() )
        return false;

    if( settings->m_IsLiveHighlightShiftOnly && !m_isShiftDown )
        return false;

    // Not while a command is running (Altium's "Apply Highlight During Interactive Editing" is off), or a button is
    // down: that is a drag or a pan
    return m_isPointerInside && !m_isButtonDown && m_frame->ToolStackIsEmpty();
}


int LIVE_HIGHLIGHT::netAtPointer() const
{
    KIGFX::VIEW* view = m_frame->GetCanvas()->GetView();
    const BOARD* board = m_frame->GetBoard();

    if( !board )
        return -1;

    const VECTOR2D world = view->ToWorld( VECTOR2D( m_pointer.x, m_pointer.y ) );
    const VECTOR2I position( KiROUND( world.x ), KiROUND( world.y ) );
    const int      margin = std::max( 1, KiROUND( view->ToWorld( 2.0 ) ) );
    const BOX2I    area( position - VECTOR2I( margin, margin ), VECTOR2I( margin * 2 + 1, margin * 2 + 1 ) );

    std::vector<KIGFX::VIEW::LAYER_ITEM_PAIR> candidates;
    view->Query( area, candidates );

    const BOARD_CONNECTED_ITEM* best = nullptr;
    int                         bestScore = 0;

    for( const KIGFX::VIEW::LAYER_ITEM_PAIR& candidate : candidates )
    {
        const BOARD_ITEM* item = dynamic_cast<const BOARD_ITEM*>( candidate.first );

        if( !item || !item->IsConnected() || !item->IsOnCopperLayer() )
            continue;

        if( candidate.second >= PCB_LAYER_ID_COUNT || !view->IsLayerVisible( candidate.second ) )
            continue;

        const BOARD_CONNECTED_ITEM* connected = static_cast<const BOARD_CONNECTED_ITEM*>( item );

        if( connected->GetNetCode() <= 0 )
            continue;

        const int score = hitRank( *connected ) * 2 + ( connected->IsOnLayer( m_frame->GetActiveLayer() ) ? 1 : 0 );

        if( score <= bestScore || !connected->HitTest( position, margin ) )
            continue;

        best = connected;
        bestScore = score;
    }

    return best ? best->GetNetCode() : -1;
}


void LIVE_HIGHLIGHT::onMotion( wxMouseEvent& aEvent )
{
    aEvent.Skip();

    m_pointer = aEvent.GetPosition();
    m_isPointerInside = true;
    m_isShiftDown = aEvent.ShiftDown();
    m_isButtonDown = aEvent.ButtonIsDown( wxMOUSE_BTN_ANY );
    update();
}


void LIVE_HIGHLIGHT::onMouseButton( wxMouseEvent& aEvent )
{
    aEvent.Skip();

    m_pointer = aEvent.GetPosition();
    m_isShiftDown = aEvent.ShiftDown();
    m_isButtonDown = aEvent.GetEventType() == wxEVT_LEFT_DOWN || aEvent.GetEventType() == wxEVT_MIDDLE_DOWN
                     || aEvent.GetEventType() == wxEVT_RIGHT_DOWN;
    update();
}


void LIVE_HIGHLIGHT::onLeave( wxMouseEvent& aEvent )
{
    aEvent.Skip();

    m_isPointerInside = false;
    update();
}


void LIVE_HIGHLIGHT::onKey( wxKeyEvent& aEvent )
{
    aEvent.Skip();

    if( aEvent.GetKeyCode() == WXK_SHIFT )
    {
        m_isShiftDown = aEvent.GetEventType() == wxEVT_KEY_DOWN;
        update();
    }
    else if( m_isShiftDown != aEvent.ShiftDown() )
    {
        m_isShiftDown = aEvent.ShiftDown();
        update();
    }
}


void LIVE_HIGHLIGHT::Reevaluate()
{
    update();
}


void LIVE_HIGHLIGHT::Reset()
{
    m_timer.Stop();
    m_ramp.Snap( false );
    pickNet( -1 );
    apply();
}


void LIVE_HIGHLIGHT::update()
{
    const bool isWanted = this->isWanted();
    const int  net = isWanted ? netAtPointer() : -1;
    const bool isOn = isWanted && net >= 0;

    const int64_t now = nowMilliseconds();

    // Pointing at another net while on moves the highlight to it; it keeps its level
    if( isOn && net != m_pointedNet )
    {
        m_pointedNet = net;
        pickNet( net );
    }
    else if( !isOn )
    {
        m_pointedNet = -1;
    }

    m_ramp.SetTarget( isOn, now );

    apply();
}


/// Hand the highlight to \a aNetCode (-1 for none): the old net's items and the new one's are recolored, once
void LIVE_HIGHLIGHT::pickNet( int aNetCode )
{
    KIGFX::VIEW* view = m_frame->GetCanvas()->GetView();
    auto*        settings = static_cast<KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );

    const int before = m_outline.GetNet();

    if( before == aNetCode )
        return;

    m_outline.SetNet( aNetCode >= 0 ? m_frame->GetBoard() : nullptr, aNetCode );
    settings->SetLiveHighlight( aNetCode, settings->GetLiveHighlightLevel() );

    if( view->GetGAL() && view->GetGAL()->HasRetainedScene() )
    {
        // Only the items of the two nets change: which of them is exempt from the dim
        view->UpdateAllItemsConditionally(
                KIGFX::COLOR,
                [&]( KIGFX::VIEW_ITEM* aItem ) -> bool
                {
                    const BOARD_CONNECTED_ITEM* connected = dynamic_cast<const BOARD_CONNECTED_ITEM*>( aItem );

                    return connected && connected->GetNetCode() >= 0
                           && ( connected->GetNetCode() == before || connected->GetNetCode() == aNetCode );
                } );
    }
    else if( settings->GetLiveHighlightLevel() > 0.0 )
    {
        // Nothing is dimmed at level 0, so there is nothing to recolor yet
        view->UpdateAllLayersColor();
    }
}


/// Show the level of now, and keep the timer running exactly while the ramp moves
void LIVE_HIGHLIGHT::apply()
{
    KIGFX::VIEW* view = m_frame->GetCanvas()->GetView();
    auto*        settings = static_cast<KIGFX::PCB_RENDER_SETTINGS*>( view->GetPainter()->GetSettings() );

    const int64_t now = nowMilliseconds();
    const double  level = m_ramp.Level( now );
    const bool    isRetained = view->GetGAL() && view->GetGAL()->HasRetainedScene();
    const double  shownBefore = settings->GetLiveHighlightLevel();

    if( PCB_VIEWERS_SETTINGS_BASE* viewer = m_frame->GetViewerSettingsBase() )
        m_outline.SetOutlineColor( viewer->m_LiveHighlightOutlineColor );

    const bool isAnimating = m_ramp.IsAnimating( now );

    // A ramp that has run out lets the net go
    if( !m_ramp.IsTargetOn() && !isAnimating && m_outline.GetNet() >= 0 )
        pickNet( -1 );

    settings->SetLiveHighlight( m_outline.GetNet(), level );
    m_outline.SetLevel( level );

    if( level != shownBefore || isAnimating )
    {
        if( isRetained )
            view->InvalidateSceneLayerDims();
        else
            view->UpdateAllLayersColor();

        view->Update( &m_outline, KIGFX::ALL );
        m_frame->GetCanvas()->Refresh();
    }

    if( isAnimating && !m_timer.IsRunning() )
    {
        m_lastTickMilliseconds = 0;
        m_lastTickProcessorMilliseconds = processorMilliseconds();
        m_timer.Start( TICK_MILLISECONDS );
    }
    else if( !isAnimating && m_timer.IsRunning() )
        m_timer.Stop();

    // What a ramp cost: its frames, the time the canvas spent drawing them, and the process's processor time
    const EDA_DRAW_PANEL_GAL::PAINT_STATISTICS& paint = m_frame->GetCanvas()->GetPaintStatistics();

    if( isAnimating && !m_wasAnimating )
    {
        m_rampStartMilliseconds = now;
        m_rampStartTicks = m_tickCount;
        m_rampStartFrames = paint.m_frames;
        m_rampStartBusyMicroseconds = paint.m_busyMicroseconds;
        m_rampStartProcessClock = std::clock();
        m_rampStartOutlineMicroseconds = m_outline.GetDrawMicroseconds();
        m_rampStartOutlineDraws = m_outline.GetDrawCount();
    }
    else if( !isAnimating && m_wasAnimating )
    {
        wxLogTrace( traceLiveHighlight,
                    wxS( "ramp %s: net %d with %d outline shapes of %d vertices, %lld ms, %lld timer ticks, %lld ramps "
                         "cut short, %lld frames drawn, %.1f ms in "
                         "the canvas's paint, %.1f ms drawing the outline in %lld draws, %.1f ms of processor time, "
                         "scene %s" ),
                    m_ramp.IsTargetOn() ? wxS( "in" ) : wxS( "out" ), m_outline.GetNet(), m_outline.GetShapeCount(),
                    m_outline.GetVertexCount(), static_cast<long long>( now - m_rampStartMilliseconds ),
                    static_cast<long long>( m_tickCount - m_rampStartTicks ), static_cast<long long>( m_snapCount ),
                    static_cast<long long>( paint.m_frames - m_rampStartFrames ),
                    ( paint.m_busyMicroseconds - m_rampStartBusyMicroseconds ) / 1000.0,
                    ( m_outline.GetDrawMicroseconds() - m_rampStartOutlineMicroseconds ) / 1000.0,
                    static_cast<long long>( m_outline.GetDrawCount() - m_rampStartOutlineDraws ),
                    ( std::clock() - m_rampStartProcessClock ) * 1000.0 / CLOCKS_PER_SEC,
                    isRetained ? wxS( "retained" ) : wxS( "not retained" ) );
    }

    m_wasAnimating = isAnimating;
}


void LIVE_HIGHLIGHT::onTimer( wxTimerEvent& aEvent [[maybe_unused]] )
{
    ++m_tickCount;

    const int64_t now = nowMilliseconds();
    KIGFX::VIEW*  view = m_frame->GetCanvas()->GetView();
    const bool    isRetained = view->GetGAL() && view->GetGAL()->HasRetainedScene();

    const int64_t processorNow = processorMilliseconds();

    // Frames that cost more than the tick cannot show a ramp, only stall the pointer: go to the end of it. A late tick
    // that used no processor only waited for one, on a busy machine, and the ramp carries on from the clock.
    if( !isRetained && m_lastTickMilliseconds > 0
        && LiveHighlightIsFrameCostly( now - m_lastTickMilliseconds, processorNow - m_lastTickProcessorMilliseconds ) )
    {
        m_ramp.Snap( m_ramp.IsTargetOn() );
        ++m_snapCount;
    }

    m_lastTickProcessorMilliseconds = processorNow;
    m_lastTickMilliseconds = now;
    apply();
}

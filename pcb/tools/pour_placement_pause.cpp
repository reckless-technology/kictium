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

#include "pour_placement_pause.h"

#include <tool/tool_event.h>
#include <tools/pcb_actions.h>


PAUSED_EVENT ClassifyPausedEvent( const TOOL_EVENT& aEvent, const std::function<bool( const VECTOR2D& )>& aIsOnSymbol )
{
    // The order of the placement's event loop: the first branch that matches decides. A right-click's cancel and Esc's
    // are both cancels, and the tool-cancel with no command id is one too, so the three are told apart in this order
    if( aEvent.IsCancelFromRightClick() )
        return PAUSED_EVENT::SWALLOW;

    if( aEvent.IsCancel() && !aEvent.GetCommandId() )
        return PAUSED_EVENT::END_PLACEMENT;

    if( aEvent.IsCancelInteractive() )
        return PAUSED_EVENT::RESUME_CLOSING_PANEL;

    if( aEvent.IsActivate() || aEvent.IsAction( &PCB_ACTIONS::layerChanged ) )
        return PAUSED_EVENT::UNPAUSED;

    if( aEvent.IsAction( &PCB_ACTIONS::properties )
        || ( aEvent.IsClick( BUT_LEFT ) && aIsOnSymbol( aEvent.Position() ) ) )
        return PAUSED_EVENT::RESUME;

    if( aEvent.IsClick( BUT_LEFT ) || aEvent.IsDblClick( BUT_LEFT ) || aEvent.IsClick( BUT_RIGHT ) || aEvent.IsMotion()
        || aEvent.IsDrag( BUT_LEFT ) )
    {
        return PAUSED_EVENT::REFRESH;
    }

    return PAUSED_EVENT::PASS;
}


POUR_PLACEMENT_PAUSE::POUR_PLACEMENT_PAUSE( POUR_PAUSE_HOST& aHost, PLACEMENT_PROPERTIES_HOST* aPanel ) :
        m_host( aHost ),
        m_canPause( aPanel != nullptr ),
        m_rows( aPanel )
{
}


void POUR_PLACEMENT_PAUSE::Pause( const std::function<void()>& aShowRows )
{
    if( !m_canPause || m_isPaused )
        return;

    m_isPaused = true;

    m_host.ClearSelection();

    m_isPanelOpenedByPause = !m_host.IsPropertiesShown();

    if( m_isPanelOpenedByPause )
        m_host.ToggleProperties();

    aShowRows();

    m_host.ShowPauseSymbol();
    m_host.RefreshCanvas();
}


void POUR_PLACEMENT_PAUSE::Resume( bool aIsClosingPanel )
{
    if( !m_isPaused )
        return;

    m_isPaused = false;

    // A board changed since the last refresh of the rows leaves no choice the board does not have (#906)
    if( m_onResume )
        m_onResume();

    m_host.HidePauseSymbol();
    m_rows.Hide();
    m_host.RefreshCanvas();

    // Esc: the Properties panel goes if the pause showed it
    if( aIsClosingPanel )
        closePanelOpenedByPause();
}


void POUR_PLACEMENT_PAUSE::End()
{
    m_isPaused = false;
    m_host.HidePauseSymbol();
    m_rows.Hide();
    closePanelOpenedByPause();
}


void POUR_PLACEMENT_PAUSE::closePanelOpenedByPause()
{
    if( m_isPanelOpenedByPause && m_host.IsPropertiesShown() )
        m_host.ToggleProperties();

    m_isPanelOpenedByPause = false;
}

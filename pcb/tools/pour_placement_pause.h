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

#ifndef POUR_PLACEMENT_PAUSE_H
#define POUR_PLACEMENT_PAUSE_H

#include <functional>

#include <math/vector2d.h>
#include <widgets/placement_properties.h>

class TOOL_EVENT;


/**
 * What a paused pour does with an event (#947), in the order the placement's event loop reads them: the first that
 * matches decides, so the order is part of the behavior (ClassifyPausedEvent()).
 */
enum class PAUSED_EVENT
{
    /// A right-click's cancel: it neither closes the shape nor resumes
    SWALLOW,

    /// The tool-cancel event with no command id, which a board reload or revert (TOOL_MANAGER::ResetTools), a
    /// document tab's switch away from the board (DeactivateTool) and another tool's cancel send. The placement belongs
    /// to one board, so it ends, and its rows go off the panel with it (#907)
    END_PLACEMENT,

    /// Esc (any other cancel): resume, keeping the corners placed so far, and close the Properties panel if the pause
    /// opened it
    RESUME_CLOSING_PANEL,

    /// Another tool's activation, or a layer change: what the placement does unpaused (the activation leaves the
    /// placement; a layer change sets the next pour's layer)
    UNPAUSED,

    /// Tab again (the Properties action), or a left click on the pause symbol
    RESUME,

    /// A click, a double click, a right click, a drag or a motion away from the symbol: it places no corner, and the
    /// symbol follows the view as it is panned or zoomed
    REFRESH,

    /// Anything else goes on to other tools
    PASS
};


/**
 * What a paused pour does with \a aEvent. \a aIsOnSymbol says whether a point is on the pause symbol; it is asked only
 * for a left click.
 */
PAUSED_EVENT ClassifyPausedEvent( const TOOL_EVENT& aEvent, const std::function<bool( const VECTOR2D& )>& aIsOnSymbol );


/// What a pour's pause asks of the editor: the selection, the Properties panel, the pause symbol and the canvas
class POUR_PAUSE_HOST
{
public:
    virtual ~POUR_PAUSE_HOST() = default;

    /// Clear the selection: the panel shows the selection when there is one, and the pour just placed is selected
    virtual void ClearSelection() = 0;

    virtual bool IsPropertiesShown() const = 0;
    virtual void ToggleProperties() = 0;

    /// Show the pause symbol on the canvas, making it the first time
    virtual void ShowPauseSymbol() = 0;
    virtual void HidePauseSymbol() = 0;
    virtual bool IsOnPauseSymbol( const VECTOR2D& aPoint ) const = 0;

    virtual void RefreshCanvas() = 0;
};


/**
 * The pause of a pour's placement (Altium style; #947 took it out of DRAWING_TOOL::DrawZone): Tab pauses, the
 * Properties panel shows the pour's rows, and a pause symbol sits on the canvas. Tab again or a click on the symbol
 * resumes; Esc resumes and closes the panel if the pause opened it; a tool reset ends the placement (PAUSED_EVENT).
 *
 * It owns the rows' session (#810): its rows leave the panel when it is resumed or ended, and when it is destroyed, on
 * any path out of the placement.
 */
class POUR_PLACEMENT_PAUSE
{
public:
    /// A pause over \a aHost, showing its rows on \a aPanel; with no panel it never pauses (CanPause())
    POUR_PLACEMENT_PAUSE( POUR_PAUSE_HOST& aHost, PLACEMENT_PROPERTIES_HOST* aPanel );

    POUR_PLACEMENT_PAUSE( const POUR_PLACEMENT_PAUSE& ) = delete;
    POUR_PLACEMENT_PAUSE& operator=( const POUR_PLACEMENT_PAUSE& ) = delete;

    /// There is a Properties panel to show the rows on
    bool CanPause() const { return m_canPause; }

    bool IsPaused() const { return m_isPaused; }

    /// True while the pause has opened the Properties panel, which was hidden
    bool IsPanelOpenedByPause() const { return m_isPanelOpenedByPause; }

    /// The rows' session, which \a aShowRows of Pause() puts the rows on
    PLACEMENT_PROPERTIES_SESSION& Rows() { return m_rows; }

    /// Run when the placement resumes, before the rows go: bring what the rows chose back onto the board (#906)
    void SetOnResume( std::function<void()> aOnResume ) { m_onResume = std::move( aOnResume ); }

    /**
     * Pause, unless paused or without a panel: clear the selection, open the panel if it is hidden, show the rows
     * (\a aShowRows puts them on Rows()), show the pause symbol and refresh the canvas.
     */
    void Pause( const std::function<void()>& aShowRows );

    /**
     * Resume, if paused: run the resume function, hide the symbol, take the rows off and refresh the canvas. With
     * \a aIsClosingPanel (Esc), close the panel if the pause opened it.
     */
    void Resume( bool aIsClosingPanel );

    /// End the placement while paused (PAUSED_EVENT::END_PLACEMENT): hide the symbol, take the rows off, and close the
    /// panel if the pause opened it
    void End();

    /// Take the rows off the panel, if they are on it
    void HideRows() { m_rows.Hide(); }

    bool IsOnSymbol( const VECTOR2D& aPoint ) const { return m_host.IsOnPauseSymbol( aPoint ); }

private:
    /// Close the Properties panel if the pause opened it and it is still open
    void closePanelOpenedByPause();

    POUR_PAUSE_HOST&             m_host;
    bool                         m_canPause;
    bool                         m_isPaused = false;
    bool                         m_isPanelOpenedByPause = false;
    std::function<void()>        m_onResume;
    PLACEMENT_PROPERTIES_SESSION m_rows;
};

#endif // POUR_PLACEMENT_PAUSE_H

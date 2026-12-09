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

#ifndef PCB_3D_VIEW_H
#define PCB_3D_VIEW_H

#include <3d_canvas/board_adapter.h>
#include <3d_rendering/track_ball.h>
#include <3d_viewer/eda_3d_viewer_settings.h>
#include <3d_viewer/eda_3d_docked_view.h>
#include <tool/tools_holder.h>

#include <wx/panel.h>

class BOARD;
class EDA_3D_CANVAS;
class FOOTPRINT;
class PCB_EDIT_FRAME;
class WX_INFOBAR;
class wxShowEvent;

/**
 * The board in 3D, shown in the Board tab of the PCB editor in place of the 2D canvas (3D Layout Mode).
 *
 * The view is a panel of the editor's window with its own adapter, camera, tool manager and dispatcher, as the 3D
 * model preview has. The editor makes it the first time it is asked for and keeps it, hidden, while the 2D canvas is
 * shown, so the camera is where it was left when the view comes back.
 *
 * Its canvas has a GL context of its own, not shared with the 2D canvas's. Each canvas makes its context current on
 * its own window only while it draws, through the context manager's lock, so the two never hold each other's. The
 * host hides this panel, never the canvas itself: a hidden canvas cannot have its context made current, and the
 * canvas makes it current again when it is destroyed. A canvas that is not on screen draws nothing.
 */
class PCB_3D_VIEW : public wxPanel, public TOOLS_HOLDER, public EDA_3D_DOCKED_VIEW
{
public:
    PCB_3D_VIEW( wxWindow* aParent, PCB_EDIT_FRAME* aFrame );
    ~PCB_3D_VIEW() override;

    wxWindow* GetToolCanvas() const override;
    void      CommonSettingsChanged( int aFlags ) override;

    BOARD_ADAPTER& GetAdapter() override { return m_boardAdapter; }
    CAMERA&        GetCurrentCamera() override { return m_currentCamera; }
    void           ShowPcbEditor() override;
    void           ReloadBoard() override;

    /// Give the keys to the 3D canvas, not to the panel around it.
    void SetFocus() override;

    /**
     * The board was edited: shown, the view loads it again at once; hidden, it is only marked stale and is loaded
     * when it is next shown, so the 2D editor pays nothing for it.
     */
    void MarkBoardChanged();

    /**
     * The editor's selection changed. The view draws the selected parts highlighted, reading the selection as it
     * draws, so a shown view is drawn again and a hidden one needs nothing: it draws when it is next shown.
     */
    void SelectionChanged();

    /// The editor's board object was replaced (a board was opened): the view takes the new one.
    void SetBoard( BOARD* aBoard );

    /// True when the board changed after the view was last drawn and the view has not loaded it since.
    bool IsStale() const { return m_isStale; }

    EDA_3D_CANVAS* GetCanvas() const { return m_canvas; }

private:
    /// Load the board into the canvas again, now or at its next frame, and redraw.
    void reload();

    void onShow( wxShowEvent& aEvent );

    /// A click in the view: select the footprint under it in the editor, or clear the selection when there is none.
    void selectFootprint( FOOTPRINT* aFootprint );

    PCB_EDIT_FRAME* m_frame;

    /// The view's own settings, so its colors do not follow the separate viewer's preset.
    EDA_3D_VIEWER_SETTINGS m_settings;
    BOARD_ADAPTER          m_boardAdapter;
    TRACK_BALL             m_trackBallCamera;
    CAMERA&                m_currentCamera;
    EDA_3D_CANVAS*         m_canvas;
    WX_INFOBAR*            m_infoBar;
    bool                   m_isStale;
};

#endif // PCB_3D_VIEW_H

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
#ifndef FOOTPRINT_3D_PREVIEW_PANEL_H
#define FOOTPRINT_3D_PREVIEW_PANEL_H

#include <memory>

#include <wx/panel.h>

#include <3d_canvas/board_adapter.h>
#include <3d_rendering/track_ball.h>
#include <kiway_holder.h>
#include <widgets/footprint_3d_preview.h>

class BOARD;
class EDA_3D_CANVAS;

/**
 * The 3D view of one library footprint, as the footprint chooser shows it (FOOTPRINT_CHOOSER_FRAME's 3D canvas), for a
 * window outside the PCB editor: a board of its own holds the footprint on a 1.6 mm two-layer stackup, and its 3D
 * models come from the project's 3D cache.
 */
class FOOTPRINT_3D_PREVIEW_PANEL : public wxPanel, public KIWAY_HOLDER, public FOOTPRINT_3D_PREVIEW_PANEL_BASE
{
public:
    FOOTPRINT_3D_PREVIEW_PANEL( KIWAY* aKiway, wxWindow* aParent );
    ~FOOTPRINT_3D_PREVIEW_PANEL() override;

    bool      DisplayFootprint( const LIB_ID& aFootprint ) override;
    void      Shutdown() override;
    wxWindow* GetWindow() override { return this; }

private:
    std::unique_ptr<BOARD> m_board;
    BOARD_ADAPTER          m_boardAdapter;
    TRACK_BALL             m_camera;
    EDA_3D_CANVAS*         m_canvas;
    bool                   m_isShutDown;
};

#endif // FOOTPRINT_3D_PREVIEW_PANEL_H

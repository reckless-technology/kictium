/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef EDA_3D_DOCKED_VIEW_H
#define EDA_3D_DOCKED_VIEW_H

class BOARD_ADAPTER;
class CAMERA;

/**
 * A 3D view of a board that lives inside an editor's own window, in place of its 2D canvas, rather than in the 3D
 * viewer frame. It is the tool holder of its canvas, and the 3D viewer's tools reach the view through this interface
 * for what they would otherwise ask of the viewer frame.
 */
class EDA_3D_DOCKED_VIEW
{
public:
    virtual ~EDA_3D_DOCKED_VIEW() = default;

    virtual BOARD_ADAPTER& GetAdapter() = 0;
    virtual CAMERA&        GetCurrentCamera() = 0;

    /// Show the editor's 2D canvas in place of this view; the view is kept, with its camera, for the next time.
    virtual void ShowPcbEditor() = 0;

    /// Load the board again and redraw it.
    virtual void ReloadBoard() = 0;
};

#endif // EDA_3D_DOCKED_VIEW_H

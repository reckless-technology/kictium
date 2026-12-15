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
#ifndef FOOTPRINT_3D_PREVIEW_H
#define FOOTPRINT_3D_PREVIEW_H

#include <import_export.h>

class KIWAY;
class LIB_ID;
class wxWindow;

/**
 * A 3D view of one library footprint, with its 3D models, for a window outside the PCB editor (the symbol editor's
 * Editor pane). The implementation is in the PCB code and is made through its KIFACE, as the 2D footprint preview is.
 */
class APIEXPORT FOOTPRINT_3D_PREVIEW_PANEL_BASE
{
public:
    virtual ~FOOTPRINT_3D_PREVIEW_PANEL_BASE() = default;

    /// Show a footprint of the footprint libraries; false when it could not be loaded, and the view is then empty.
    virtual bool DisplayFootprint( const LIB_ID& aFootprint ) = 0;

    /// Stop the canvas drawing, before the window that holds it is destroyed.
    virtual void Shutdown() = 0;

    /// The window to place in a sizer.
    virtual wxWindow* GetWindow() = 0;

    /// Make one through the PCB KIFACE; nullptr when the PCB code cannot be loaded.
    static FOOTPRINT_3D_PREVIEW_PANEL_BASE* Create( wxWindow* aParent, KIWAY& aKiway );
};

#endif // FOOTPRINT_3D_PREVIEW_H

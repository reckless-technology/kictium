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

#ifndef IPC_PACKAGE_DIAGRAM_H
#define IPC_PACKAGE_DIAGRAM_H

#include <memory>

#include <wx/panel.h>

#include "ipc_land_pattern.h"

/**
 * The picture of the IPC Compliant Footprint Wizard: a package of the chosen family drawn from above, with its
 * dimensions marked by the letter the dimensions page asks for (L, W and T of a chip; E, E1, D, L, b and e of a small
 * outline package, and so on), or the land pattern the wizard has made, for the preview. It draws with the system's
 * colors, telling its parts apart by lightness and not by hue.
 */
class IPC_PACKAGE_DIAGRAM : public wxPanel
{
public:
    IPC_PACKAGE_DIAGRAM( wxWindow* aParent, const wxSize& aSize );

    /// The package of a family, with its dimension letters when \a aLabels is set.
    void ShowFamily( IPC7351::PACKAGE_FAMILY aFamily, bool aLabels );

    /// A land pattern: pads, courtyard, silkscreen and fabrication outline.
    void ShowLandPattern( const IPC7351::LAND_PATTERN& aPattern );

private:
    void onPaint( wxPaintEvent& aEvent );

    enum class SHOWING
    {
        FAMILY,
        LAND_PATTERN
    };

    SHOWING                  m_showing = SHOWING::FAMILY;
    IPC7351::PACKAGE_FAMILY  m_family = IPC7351::PACKAGE_FAMILY::CHIP;
    bool                     m_labels = false;
    IPC7351::LAND_PATTERN    m_pattern;
};

#endif

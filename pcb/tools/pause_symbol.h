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

#pragma once

#include <eda_item.h>
#include <math/vector2d.h>

namespace KIGFX
{
class VIEW;
}


/**
 * The large pause symbol that sits in the middle of the canvas while a placement is paused with Tab (#298), as
 * Altium's does; a click on it resumes the placement. It is a disc with two bars, the same size on screen at any zoom,
 * drawn each frame at the center of the view, so it follows a pan and a zoom.
 */
class PAUSE_SYMBOL : public EDA_ITEM
{
public:
    explicit PAUSE_SYMBOL( KIGFX::VIEW* aView );
    ~PAUSE_SYMBOL() override;

    /// Draw the symbol at the center of the view.
    void Show();

    /// Remove the symbol from the view.
    void Hide();

    bool IsShown() const { return m_isShown; }

    /// True when \a aPoint, in board coordinates, is on the symbol.
    bool Contains( const VECTOR2D& aPoint ) const;

    /// The symbol's diameter on screen, in pixels.
    static constexpr double DIAMETER_PIXELS = 120.0;

    const BOX2I ViewBBox() const override
    {
        BOX2I bbox;
        bbox.SetMaximum(); // always drawn, so that it stays at the center of the view
        return bbox;
    }

    std::vector<int> ViewGetLayers() const override;

    void ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;

    bool HitTest( const VECTOR2I&, int = 0 ) const override { return false; }

    wxString GetClass() const override { return wxT( "PAUSE_SYMBOL" ); }

#if defined( DEBUG )
    void Show( int, std::ostream& ) const override {}
#endif

private:
    KIGFX::VIEW* m_view;
    bool         m_isShown = false;
};

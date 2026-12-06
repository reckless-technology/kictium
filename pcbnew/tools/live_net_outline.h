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

#ifndef LIVE_NET_OUTLINE_H
#define LIVE_NET_OUTLINE_H

#include <cstdint>
#include <vector>

#include <gal/color4d.h>
#include <geometry/shape_poly_set.h>
#include <lset.h>
#include <math/box2.h>
#include <view/view_item.h>

class BOARD;


/**
 * The outline Altium's live net highlighting draws round every object of the net under the cursor (#222), on the
 * general purpose overlay layer, in the outline color and in a casing (black or white, see LiveHighlightCasingColor())
 * so that it reads by luminance and not by hue on any board.
 *
 * The shapes are gathered once, when the net is set, and only the alpha changes while the highlight ramps, so a ramp
 * redraws this item (a few milliseconds even for a net of thousands of objects) and rebuilds nothing.
 */
class LIVE_NET_OUTLINE : public KIGFX::VIEW_ITEM
{
public:
    /// The width of the outline and of the casing under it, in screen pixels
    static constexpr double OUTLINE_PIXELS = 2.0;
    static constexpr double CASING_PIXELS = 4.0;

    LIVE_NET_OUTLINE() = default;

    /// Gather the shapes of the copper objects of \a aNetCode, or of none for a negative code
    void SetNet( const BOARD* aBoard, int aNetCode );

    int          GetNet() const { return m_netCode; }
    const BOARD* GetBoard() const { return m_board; }
    bool         IsEmpty() const { return m_shapes.empty(); }
    int          GetShapeCount() const { return static_cast<int>( m_shapes.size() ); }
    int          GetVertexCount() const { return m_vertexCount; }

    /// Time ViewDraw() has taken and how often it ran, for the performance check
    int64_t GetDrawMicroseconds() const { return m_drawMicroseconds; }
    int64_t GetDrawCount() const { return m_drawCount; }

    /// How much of the outline shows, 0 to 1: its alpha
    void   SetLevel( double aLevel ) { m_level = aLevel; }
    double GetLevel() const { return m_level; }

    void                  SetOutlineColor( const KIGFX::COLOR4D& aColor ) { m_outlineColor = aColor; }
    const KIGFX::COLOR4D& GetOutlineColor() const { return m_outlineColor; }

    // VIEW_ITEM
    wxString         GetClass() const override { return wxS( "LIVE_NET_OUTLINE" ); }
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;
    std::vector<int> ViewGetLayers() const override;
    double           ViewGetLOD( int aLayer, const KIGFX::VIEW* aView ) const override;

private:
    struct SHAPE
    {
        SHAPE_POLY_SET m_shape;
        BOX2I          m_box;
        LSET           m_layers; ///< the copper layers it is on: drawn if any is shown
    };

    const BOARD*       m_board = nullptr;
    int                m_netCode = -1;
    int                m_vertexCount = 0;
    mutable int64_t    m_drawMicroseconds = 0;
    mutable int64_t    m_drawCount = 0;
    double             m_level = 0.0;
    KIGFX::COLOR4D     m_outlineColor = KIGFX::COLOR4D( 1.0, 0.96, 0.62, 1.0 );
    std::vector<SHAPE> m_shapes;
};

#endif // LIVE_NET_OUTLINE_H

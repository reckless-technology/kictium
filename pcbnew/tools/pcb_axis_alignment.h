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
#ifndef PCB_AXIS_ALIGNMENT_H
#define PCB_AXIS_ALIGNMENT_H

#include <optional>
#include <unordered_set>
#include <vector>

#include <gal/color4d.h>
#include <math/vector2d.h>
#include <view/view_item.h>

#include <eda_item.h>
#include <wx/string.h>

class BOARD;
class BOARD_ITEM;
class PCB_BASE_EDIT_FRAME;

namespace KIGFX
{
class VIEW;
}


/**
 * @file pcb_axis_alignment.h
 * Axis alignment while moving (Altium's Axes snap, on in the Ctrl+E panel): the point being carried, the pick point,
 * lines up horizontally or vertically with the hotspot of another object when it comes within the snap range. It aligns
 * the pick point and not the part's pads. The decision needs no window, so it is tested on its own; the overlay draws
 * the line from the hotspot to the point, and a ring at the point.
 */

/// A point an axis can align to, with what it is, for the status bar
struct AXIS_HOTSPOT
{
    VECTOR2I position;
    wxString description; ///< "Pad R1-2", "Via", "Track"

    bool operator==( const AXIS_HOTSPOT& aOther ) const = default;
};


/// The pick point after alignment, and the hotspot each axis took it to
struct AXIS_ALIGNMENT
{
    VECTOR2I                    position;
    std::optional<AXIS_HOTSPOT> xHotspot; ///< set when x was taken to this hotspot's x
    std::optional<AXIS_HOTSPOT> yHotspot; ///< set when y was taken to this hotspot's y

    bool IsAligned() const { return xHotspot || yHotspot; }
};


/**
 * Take \a aPoint to the nearest hotspot column and to the nearest hotspot row within \a aRange of it, each axis on its
 * own, so a point can be taken in x to one object and in y to another. A hotspot at the point itself is a hotspot.
 *
 * @param aRange the most an axis moves the point, in internal units; not above zero aligns nothing.
 */
AXIS_ALIGNMENT AlignToAxes( const VECTOR2I& aPoint, const std::vector<AXIS_HOTSPOT>& aHotspots, int aRange );

/// What the status bar says of an alignment: each distinct object in brackets, "[Pad R1-2] [Via]"; empty if none
wxString AxisAlignmentStatusText( const AXIS_ALIGNMENT& aAlignment );

/**
 * The hotspots of the board: the centers of its pads and vias and the ends of its tracks on visible layers, leaving
 * out whatever is in \a aMoving (a footprint and its pads, or a track) since those travel with the point.
 */
std::vector<AXIS_HOTSPOT> CollectAxisHotspots( const BOARD&                                 aBoard,
                                               const std::unordered_set<const BOARD_ITEM*>& aMoving );

/// The color the line and ring are drawn in: white or black, whichever contrasts more with \a aBackground
KIGFX::COLOR4D AxisAlignmentColor( const KIGFX::COLOR4D& aBackground );


/// The view item that draws an alignment: a thin line from each aligned hotspot to the point, and a small ring at it
class AXIS_ALIGNMENT_OVERLAY : public EDA_ITEM
{
public:
    AXIS_ALIGNMENT_OVERLAY();

    /// Show this alignment (nothing is drawn when it aligns nothing)
    void Set( const AXIS_ALIGNMENT& aAlignment, const KIGFX::COLOR4D& aColor );

    const AXIS_ALIGNMENT& GetAlignment() const { return m_alignment; }

    std::vector<int> ViewGetLayers() const override;
    const BOX2I      ViewBBox() const override;
    void             ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;

    wxString GetClass() const override { return wxT( "AXIS_ALIGNMENT_OVERLAY" ); }

#if defined( DEBUG )
    void Show( int aNestLevel, std::ostream& aOutStream ) const override {}
#endif

private:
    AXIS_ALIGNMENT m_alignment;
    KIGFX::COLOR4D m_color;
};


/**
 * Axis alignment for the length of one move: gathers the hotspots once, aligns the pick point each time it is asked,
 * keeps the overlay in the view and the status bar's bracketed names up to date, and takes them away when it ends.
 */
class AXIS_ALIGNMENT_TRACKER
{
public:
    /// @param aMoving what travels with the pick point, and so is no hotspot
    AXIS_ALIGNMENT_TRACKER( PCB_BASE_EDIT_FRAME* aFrame, KIGFX::VIEW* aView, const BOARD& aBoard,
                            const std::unordered_set<const BOARD_ITEM*>& aMoving );
    ~AXIS_ALIGNMENT_TRACKER();

    AXIS_ALIGNMENT_TRACKER( const AXIS_ALIGNMENT_TRACKER& ) = delete;
    AXIS_ALIGNMENT_TRACKER& operator=( const AXIS_ALIGNMENT_TRACKER& ) = delete;

    /// The pick point aligned (ten screen pixels either way), or as it was when Axes is off
    VECTOR2I Align( const VECTOR2I& aPoint );

    /// Draw and say nothing
    void Clear();

private:
    void show( const AXIS_ALIGNMENT& aAlignment );

    PCB_BASE_EDIT_FRAME*      m_frame;
    KIGFX::VIEW*              m_view;
    std::vector<AXIS_HOTSPOT> m_hotspots;
    AXIS_ALIGNMENT_OVERLAY    m_overlay;
    bool                      m_isOverlayInView = false;
    wxString                  m_statusText;
};

#endif // PCB_AXIS_ALIGNMENT_H

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef PCB_PLANNING_MODE_H
#define PCB_PLANNING_MODE_H

#include <gal/color4d.h>
#include <lset.h>
#include <view/view_item.h>
#include <eda_item.h>
#include <board.h>

namespace KIGFX
{
class VIEW;
}


/**
 * @file pcb_planning_mode.h
 * Board Planning Mode (key `1`; key `2` goes back to the 2D layout): the board drawn as a solid region, everything
 * else ghosted, and only the mechanical and edge layers left in the layer tab bar.
 */

/**
 * The layers kept in Board Planning Mode: Edge.Cuts, the margin and every drawing, comment, eco and user layer the
 * board has, which are KiCad's mechanical layers. Copper, silkscreen, mask, paste, courtyard and fabrication layers are
 * left out, so the tab bar, which follows the visible layers, shows only these.
 */
LSET PlanningModeLayers( const LSET& aEnabled );

/// The colors of the planning view. They are chosen by luminance, never by hue (the tests hold the contrast).
struct PLANNING_COLORS
{
    KIGFX::COLOR4D m_region; ///< the board, a bright solid fill
    KIGFX::COLOR4D m_ghost;  ///< everything else, much darker than the region
};

PLANNING_COLORS PlanningModeColors();

/**
 * Whether the PCB editor is in Board Planning Mode. The Design menu reads it (its entries for planning mode are only
 * there while it is on), and PCB_CONTROL sets it as the mode starts and ends.
 */
bool PlanningModeActive();
bool PlanningModeInactive();
void SetPlanningModeActive( bool aActive );

/// WCAG relative luminance of a color, 0 (black) to 1 (white)
double RelativeLuminance( const KIGFX::COLOR4D& aColor );


/**
 * The planning view's drawing: the board shape as one solid region, then footprints, tracks and vias as ghosts on it.
 * It sits on the lowest view layer, so the mechanical layers draw over it. It reads the board each time it is drawn;
 * PCB_PLANNING_VIEW asks for the redraw when the board changes.
 */
class PCB_PLANNING_ITEM : public EDA_ITEM
{
public:
    PCB_PLANNING_ITEM( BOARD* aBoard );

    const BOX2I ViewBBox() const override
    {
        BOX2I bbox;
        bbox.SetMaximum();
        return bbox;
    }

    std::vector<int> ViewGetLayers() const override;

    void ViewDraw( int aLayer, KIGFX::VIEW* aView ) const override;

    bool HitTest( const VECTOR2I&, int = 0 ) const override { return false; }

    wxString GetClass() const override { return wxT( "PCB_PLANNING_ITEM" ); }

#if defined( DEBUG )
    void Show( int, std::ostream& ) const override {}
#endif

private:
    BOARD* m_board;
};


/// Puts the planning item on a view for as long as it lives, and redraws it when the board changes
class PCB_PLANNING_VIEW : public BOARD_LISTENER
{
public:
    PCB_PLANNING_VIEW( BOARD* aBoard, KIGFX::VIEW* aView );
    ~PCB_PLANNING_VIEW() override;

    PCB_PLANNING_VIEW( const PCB_PLANNING_VIEW& ) = delete;
    PCB_PLANNING_VIEW& operator=( const PCB_PLANNING_VIEW& ) = delete;

    /// Put the item back on the view after the canvas was rebuilt
    void Reattach();

    void OnBoardItemAdded( BOARD&, BOARD_ITEM* ) override { redraw(); }
    void OnBoardItemsAdded( BOARD&, std::vector<BOARD_ITEM*>& ) override { redraw(); }
    void OnBoardItemRemoved( BOARD&, BOARD_ITEM* ) override { redraw(); }
    void OnBoardItemsRemoved( BOARD&, std::vector<BOARD_ITEM*>& ) override { redraw(); }
    void OnBoardItemChanged( BOARD&, BOARD_ITEM* ) override { redraw(); }
    void OnBoardItemsChanged( BOARD&, std::vector<BOARD_ITEM*>& ) override { redraw(); }
    void OnBoardCompositeUpdate( BOARD&, std::vector<BOARD_ITEM*>&, std::vector<BOARD_ITEM*>&,
                                 std::vector<BOARD_ITEM*>& ) override
    {
        redraw();
    }

private:
    void redraw();

    BOARD*            m_board;
    KIGFX::VIEW*      m_view;
    PCB_PLANNING_ITEM m_item;
};

#endif // PCB_PLANNING_MODE_H

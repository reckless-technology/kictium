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

#ifndef PCB_BOARD_SHAPE_H
#define PCB_BOARD_SHAPE_H


#include <vector>

#include <layer_ids.h>
#include <wx/string.h>

class BOARD;
class COMMIT;
class PCB_SHAPE;


/**
 * @file pcb_board_shape.h
 * The Design > Board Shape commands (`D` `S` ...), as far as KiCad has a counterpart: the board shape is the graphics on
 * Edge.Cuts. Nothing here opens a window, so a test can run a command on a constructed board.
 */

/// What Define from Selected Objects does with the outline already on the board
enum class BOARD_SHAPE_MODE
{
    REPLACE_OUTLINE, ///< Define from Selected Objects: the selection becomes the whole board shape
    ADD_CUTOUT       ///< Define Board Cutout: the selection joins the board shape, and a closed one inside is a hole
};

/// What a board shape command did
struct BOARD_SHAPE_RESULT
{
    int      m_changed = 0; ///< shapes put on Edge.Cuts (define) or created (primitives)
    int      m_removed = 0; ///< shapes of the old outline taken off the board
    wxString m_error;       ///< why nothing was done; empty when something was

    bool IsOk() const { return m_error.IsEmpty(); }
};

/**
 * The shapes of the selection that can define a board shape: board level graphics that are closed (rectangle, circle,
 * polygon, closed Bezier) or that chain with the others into closed outlines (lines, arcs).
 *
 * @param aSelected any selected shapes; footprint graphics and shapes on no board are ignored.
 * @param aError    set when nothing usable is left, or when lines and arcs do not close.
 */
std::vector<PCB_SHAPE*> ShapesForBoardShape( const std::vector<PCB_SHAPE*>& aSelected, wxString* aError );

/**
 * Define from Selected Objects and Define Board Cutout: move the usable selected shapes to Edge.Cuts, unfilled, with the
 * board's edge line width. REPLACE_OUTLINE also removes the shapes that were on Edge.Cuts and are not selected.
 * Every change is staged on @a aCommit; the caller pushes it.
 */
BOARD_SHAPE_RESULT DefineBoardShape( BOARD& aBoard, const std::vector<PCB_SHAPE*>& aSelected, BOARD_SHAPE_MODE aMode,
                                     COMMIT& aCommit );

/**
 * Create Primitives From Board Shape: a copy of every Edge.Cuts shape of the board on @a aLayer. The layer Edge.Cuts
 * itself is refused.
 */
BOARD_SHAPE_RESULT CreatePrimitivesFromBoardShape( BOARD& aBoard, PCB_LAYER_ID aLayer, COMMIT& aCommit );

/**
 * Redefine Board Shape (`D` `R` in Board Planning Mode): the closed outline @a aOutline, drawn on Edge.Cuts and not yet
 * on the board, replaces the board shape. Every board level shape on Edge.Cuts is removed, cutouts included, and the new
 * one is added; both are staged on @a aCommit.
 *
 * @param aOutline a polygon, rectangle, circle or closed Bezier on Edge.Cuts; refused when it is not closed.
 */
BOARD_SHAPE_RESULT RedefineBoardShape( BOARD& aBoard, PCB_SHAPE* aOutline, COMMIT& aCommit );

/// The board's shape as it can be edited and moved: every board level shape on Edge.Cuts (Edit and Move Board Shape)
std::vector<PCB_SHAPE*> BoardShapeItems( BOARD& aBoard );

/// The layer the primitives go to when the active layer is Edge.Cuts or not a drawing layer: Dwgs.User
PCB_LAYER_ID PrimitivesTargetLayer( PCB_LAYER_ID aActiveLayer );

#endif // PCB_BOARD_SHAPE_H

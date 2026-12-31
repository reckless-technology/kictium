/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2020 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * @author Maciej Suminski <maciej.suminski@cern.ch>
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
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

#ifndef __EDIT_TOOL_H
#define __EDIT_TOOL_H

#include <math/vector2d.h>
#include <base_units.h>
#include <tools/board_session_mark.h>
#include <tools/pcb_move_placement.h>
#include <tools/pcb_tool_base.h>
#include <tools/pcb_selection_tool.h>
#include <status_popup.h>
#include <unordered_set>
#include <vector>


class BOARD_COMMIT;
class BOARD_ITEM;
class CONNECTIVITY_DATA;
class PCB_SHAPE;
class STATUS_TEXT_POPUP;

namespace KIGFX::PREVIEW
{
class RULER_ITEM;
}


/**
 * The interactive edit tool.
 *
 * Allows one to move, rotate, flip and change properties of items selected using the
 * pcb.InteractiveSelection tool.
 */
/**
 * The values the edit tool's commands remember from one use to the next, for one board (#831): a newly loaded board
 * starts each from its default again.
 */
class EDIT_TOOL_SESSION_VALUES
{
public:
    static constexpr int  TRACK_FILLET_RADIUS = 0;                     ///< Fillet Tracks' radius
    static constexpr int  LINE_FILLET_RADIUS = pcbIUScale.mmToIU( 1 ); ///< Fillet Lines' radius
    static constexpr int  SIMPLIFY_TOLERANCE = pcbIUScale.mmToIU( 3 ); ///< Simplify Shapes' tolerance
    static constexpr int  HEAL_TOLERANCE = pcbIUScale.mmToIU( 3 );     ///< Heal Shapes' tolerance
    static constexpr int  DOGBONE_RADIUS = pcbIUScale.mmToIU( 1 );     ///< Dogbone Corners' arc radius
    static constexpr bool DOES_DOGBONE_ADD_SLOTS = true;               ///< Dogbone Corners' slots in acute corners
    static constexpr int  CHAMFER_SETBACK = pcbIUScale.mmToIU( 1 );    ///< Chamfer Lines' setback, the KLC Fab default

    int  trackFilletRadius = TRACK_FILLET_RADIUS;
    int  lineFilletRadius = LINE_FILLET_RADIUS;
    int  simplifyTolerance = SIMPLIFY_TOLERANCE;
    int  healTolerance = HEAL_TOLERANCE;
    int  dogboneRadius = DOGBONE_RADIUS;
    bool doesDogboneAddSlots = DOES_DOGBONE_ADD_SLOTS;
    int  chamferSetback = CHAMFER_SETBACK;

    /// Every value back to its default when \a aBoard is a board not seen before (BOARD_SESSION_MARK)
    void FollowBoard( const BOARD* aBoard )
    {
        if( !m_board.TakeIsNewBoard( aBoard ) )
            return;

        trackFilletRadius = TRACK_FILLET_RADIUS;
        lineFilletRadius = LINE_FILLET_RADIUS;
        simplifyTolerance = SIMPLIFY_TOLERANCE;
        healTolerance = HEAL_TOLERANCE;
        dogboneRadius = DOGBONE_RADIUS;
        doesDogboneAddSlots = DOES_DOGBONE_ADD_SLOTS;
        chamferSetback = CHAMFER_SETBACK;
    }

private:
    BOARD_SESSION_MARK m_board;
};


class EDIT_TOOL : public PCB_TOOL_BASE
{
public:
    EDIT_TOOL();

    /// @copydoc TOOL_INTERACTIVE::Reset()
    void Reset( RESET_REASON aReason ) override;

    /// @copydoc TOOL_INTERACTIVE::Init()
    bool Init() override;

    /// Find an item and start moving.
    int GetAndPlace( const TOOL_EVENT& aEvent );

    /**
     * Altium's Move Component: prompt "Moving Component", take a click on a footprint, pick that footprint up at the
     * point clicked (it does not jump to the cursor) and move it. Everything else dims while it moves, a click places
     * it, Esc puts it back and one undo reverts the move.
     */
    int MoveComponent( const TOOL_EVENT& aEvent );

    /**
     * Main loop in which events are handled.
     */
    int Move( const TOOL_EVENT& aEvent );

    /**
     * Invoke the PNS router to drag tracks or do an offline resizing of an arc track
     * if a single arc track is selected.
     */
    int Drag( const TOOL_EVENT& aEvent );

    /**
     * Display properties window for the selected object.
     */
    int Properties( const TOOL_EVENT& aEvent );

    /**
     * Rotate currently selected items.
     */
    int Rotate( const TOOL_EVENT& aEvent );

    /**
     * Rotate currently selected items. The rotation point is the current cursor position.
     */
    int Flip( const TOOL_EVENT& aEvent );

    /**
     * Mirror the current selection. The mirror axis passes through the current point.
     */
    int Mirror( const TOOL_EVENT& aEvent );

    /**
     * Mirror the current selection interactively (around some user-defined axis)
     */
    int MirrorInteractive( const TOOL_EVENT& aEvent );

    static const std::vector<KICAD_T> MirrorableItems;

    /// Whether X or Y (a mirror in place) acts on this kind of item. A footprint is not mirrored, it is flipped to the
    /// other side with L.
    static bool CanMirrorInPlace( KICAD_T aType );

    /// The status message shown when X or Y is pressed while moving a footprint
    static wxString FootprintMirrorRefusedMessage();

    /// The same, in two short rows for the heads-up display
    static wxString FootprintMirrorRefusedNotice();

    /**
     * Set the justification on any text items (or fields) in the current selection.
     */
    int JustifyText( const TOOL_EVENT& aEvent );

    /**
     * Swap currently selected items' positions. Changes position of each item to the next.
     */
    int Swap( const TOOL_EVENT& aEvent );

    /**
     * Swap nets between selected pads and propagate to connected copper items
     * (tracks, arcs, vias) for unconstrained pin swapping.
     */
    int SwapPadNets( const TOOL_EVENT& aEvent );
    int SwapGateNets( const TOOL_EVENT& aEvent );


    /**
     * Try to fit selected footprints inside a minimal area and start movement.
     */
    int PackAndMoveFootprints( const TOOL_EVENT& aEvent );

    int ToggleFootprintAttribute( const TOOL_EVENT& aEvent );

    int ChangeTrackWidth( const TOOL_EVENT& aEvent );
    int ChangeTrackLayer( const TOOL_EVENT& aEvent );

    /**
     * Fillet (i.e. adds an arc tangent to) all selected straight tracks by a user defined radius.
     */
    int FilletTracks( const TOOL_EVENT& aEvent );

    /**
     * "Modify" graphical lines. This includes operations such as filleting, chamfering,
     * extending to meet.
     */
    int ModifyLines( const TOOL_EVENT& aEvent );

    /**
     * Make ends of selected shapes meet by extending or cutting them, or adding extra geometry.
     */
    int HealShapes( const TOOL_EVENT& aEvent );

    /**
     * Simplify the outlines of selected polygon objects
    */
    int SimplifyPolygons( const TOOL_EVENT& aEvent );

    /**
     * Create outset items from selection
     */
    int OutsetItems( const TOOL_EVENT& aEvent );

    /**
     * Modify selected polygons into a single polygon using boolean operations
     * such as merge (union) or subtract (difference)
     */
    int BooleanPolygons( const TOOL_EVENT& aEvent );

    /**
     * Delete currently selected items.
     */
    int Remove( const TOOL_EVENT& aEvent );

    void DeleteItems( const PCB_SELECTION& aItem, bool aIsCut );

    /**
     * Duplicate the current selection and starts a move action.
     */
    int Duplicate( const TOOL_EVENT& aItem );

    /**
     * @return false when every item in \a aSelection is a generator that cannot be duplicated.
     */
    static bool CanDuplicateSelection( const SELECTION& aSelection );

    /**
     * Invoke a dialog box to allow moving of the item by an exact amount.
     */
    int MoveExact( const TOOL_EVENT& aEvent );

    /// Move the selection by one grid step, or ten for the Fast actions, without starting a move.
    int Nudge( const TOOL_EVENT& aEvent );

    /**
     * Increment some aspect of the selected items.q
     */
    int Increment( const TOOL_EVENT& aEvent );

    /**
     * A selection filter which prunes the selection to contain only items of type #PCB_FOOTPRINT_T.
     */
    static void FootprintFilter( const VECTOR2I&, GENERAL_COLLECTOR& aCollector, PCB_SELECTION_TOOL* sTool );

    /**
     * A selection filter which prunes the selection to contain only items of type #PCB_PAD_T.
     */
    static void PadFilter( const VECTOR2I&, GENERAL_COLLECTOR& aCollector, PCB_SELECTION_TOOL* sTool );

    /**
     * Return true for a command which moves items, or finds one and so changes the selection.  A tool which holds an
     * item it has not yet added to the board refuses these.
     */
    static bool IsMoveOrFindAction( const TOOL_EVENT& aEvent );

private:
    /// Set up handlers for various events.
    void setTransitions() override;

    /**
     * Send the current selection to the clipboard by formatting it as a fake pcb.
     */
    int copyToClipboard( const TOOL_EVENT& aEvent );

    /**
     * Send the current selection to the clipboard as text.
     */
    int copyToClipboardAsText( const TOOL_EVENT& aEvent );

    int EditVertices( const TOOL_EVENT& aEvent );

    /**
     * Cut the current selection to the clipboard by formatting it as a fake pcb.
     */
    int cutToClipboard( const TOOL_EVENT& aEvent );

    /// Return the right modification point (e.g. for rotation), depending on the number of
    /// selected items.
    bool updateModificationPoint( PCB_SELECTION& aSelection );

    /// Starts the router's drag; aChosenPress is where the button went down on a selection made before the press
    bool invokeInlineRouter( int aDragMode, const std::optional<VECTOR2I>& aChosenPress = std::nullopt );
    bool isRouterActive() const;

    VECTOR2I getSafeMovement( const VECTOR2I& aMovement, const BOX2I& aSourceBBox, const VECTOR2D& aBBoxOffset );

    bool pickReferencePoint( const wxString& aTooltip, const wxString& aSuccessMessage,
                             const wxString& aCanceledMessage, VECTOR2I& aReferencePoint );

    /// Runs interactive move drag when @p aConstraintShapes is non null previews constraint solve live
    /// each tick and returns moved shapes for a final settle solve other callers pass null and skip it
    bool doMoveSelection( const TOOL_EVENT& aEvent, BOARD_COMMIT* aCommit, bool aAutoStart,
                          std::vector<PCB_SHAPE*>* aConstraintShapes = nullptr );

    /// Rebuilds the ratsnest for operations that require it outside the commit rebuild
    void rebuildConnectivity();

    /// Re-solve the geometric constraints of any shapes in @p aSelection after a transform.
    void reSolveConstraintsAfterEdit( const PCB_SELECTION& aSelection );

public:
    /// Collect constrainable PCB_SHAPEs in @p aSelection recursing groups and footprints so
    /// contained shapes seed clusters too shared with properties panel for drag like settle on edit
    static void collectConstraintShapes( const SELECTION& aSelection, std::vector<PCB_SHAPE*>& aShapes );

private:
    PCB_SELECTION_TOOL* m_selectionTool;
    bool                m_dragging;                         // Indicates objects are currently being dragged
    bool                m_inMoveWithReference;              // True while doMoveSelection runs a Move with Reference
    bool                m_isRerouteHandOverPending = false; // Shift+R: the router's footprint drag runs next
    bool                m_isMovingComponent; // True for a Move Component: pick up at the click, dim the rest
    COMPONENT_PUSH_MODE m_componentPushMode = COMPONENT_PUSH_MODE::IGNORE_OTHERS; // `R` while moving, per session
    wxString            m_moveNotice; // What the heads-up display says of a key the move refused
    VECTOR2I            m_cursor;     // Last cursor position (so getModificationPoint()
                                      // can avoid changes of edit reference point).
    std::unique_ptr<STATUS_TEXT_POPUP> m_statusPopup;

    static const unsigned int COORDS_PADDING; // Padding from coordinates limits for this tool

    /// What the fillet, chamfer, dogbone, simplify and heal commands remember from one use to the next, for this board
    EDIT_TOOL_SESSION_VALUES m_sessionValues;
};

#endif

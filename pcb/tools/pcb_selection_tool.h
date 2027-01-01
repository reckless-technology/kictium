/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright (C) 2013-2017 CERN
 * Copyright The KiCad Developers, see AUTHORS.TXT for contributors.
 *
 * @author Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 * @author Maciej Suminski <maciej.suminski@cern.ch>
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

#ifndef PCB_SELECTION_TOOL_H
#define PCB_SELECTION_TOOL_H

#include <functional>
#include <memory>
#include <set>
#include <vector>

#include <mouse_drag_action.h>
#include <pcbnew_settings.h>
#include <tool/actions.h>
#include <math/vector2d.h>
#include <project/board_project_settings.h>
#include <preview_items/selection_area.h>
#include <tool/action_menu.h>
#include <tool/selection_tool.h>
#include <tool/tool_menu.h>
#include <tools/click_candidates.h>
#include <tools/pcb_selection_conditions.h>
#include <tools/pcb_select_scopes.h>
#include <tools/pcb_tool_base.h>
#include <tools/pcb_selection.h>
#include <navigation.h>

class PCB_BASE_FRAME;
class BOARD_ITEM;
class GENERAL_COLLECTOR;
class PAD;
class PCB_TABLE;
class PCB_TABLECELL;

namespace KIGFX
{
class GAL;
}


/// Whether, by the left button's setting, a left drag draws a selection box, whatever is selected
inline bool DoesLeftDragSelect( MOUSE_DRAG_ACTION aLeftDragAction )
{
    return aLeftDragAction == MOUSE_DRAG_ACTION::SELECT;
}


/**
 * Whether, by the mouse settings, a left drag of selected tracks goes to the router. It decides what the drag does and
 * whether a selected track shows its center handle (#1110). The keys held are not its business.
 */
inline bool DoesTrackDragRoute( MOUSE_DRAG_ACTION aLeftDragAction, TRACK_DRAG_ACTION aTrackDragAction )
{
    return !DoesLeftDragSelect( aLeftDragAction )
           && ( aTrackDragAction == TRACK_DRAG_ACTION::DRAG || aTrackDragAction == TRACK_DRAG_ACTION::DRAG_FREE_ANGLE );
}


/**
 * The selection tool: currently supports:
 * - pick single objects (click LMB)
 * - add objects to existing selection (Shift+LMB)
 * - draw selection box (drag LMB)
 * - handles FOOTPRINTs properly (i.e. selects either FOOTPRINT or its PADs, TEXTs, etc.)
 * - takes into account high-contrast & layer visibility settings
 * - invokes InteractiveEdit tool when user starts to drag selected items
 */
class PCB_SELECTION_TOOL : public SELECTION_TOOL
{
public:
    /// Called with the drag box every time it changes, before anything is selected.
    using AREA_PREVIEW = std::function<void( KIGFX::PREVIEW::SELECTION_AREA& aArea )>;

    PCB_SELECTION_TOOL();
    ~PCB_SELECTION_TOOL();

    /// @copydoc TOOL_BASE::Init()
    bool Init() override;

    /// @copydoc TOOL_BASE::Reset()
    void Reset( RESET_REASON aReason ) override;

    void OnIdle( wxIdleEvent& aEvent );

    bool IsFootprintEditor() { return m_isFootprintEditor; }

    /**
     * The main loop.
     */
    int Main( const TOOL_EVENT& aEvent );

    /**
     * @return the set of currently selected items.
     */
    PCB_SELECTION& GetSelection();

    /**
     * Return the current selection, filtered according to aClientFilter.
     *
     * If the set is empty, performs the legacy-style hover selection.
     *
     * @param aClientFilter A callback to allow tool- or action-specific filtering.
     */
    PCB_SELECTION& RequestSelection( CLIENT_SELECTION_FILTER aClientFilter );

    /// Select a single item under cursor event handler.
    int CursorSelection( const TOOL_EVENT& aEvent );

    int SelectColumns( const TOOL_EVENT& aEvent );
    int SelectRows( const TOOL_EVENT& aEvent );
    int SelectTable( const TOOL_EVENT& aEvent );

    /// Clear current selection event handler.
    int  ClearSelection( const TOOL_EVENT& aEvent );
    void ClearSelection( bool aQuietMode = false );

    /// Select all items on the board
    int SelectAll( const TOOL_EVENT& aEvent );

    /// Unselect all items on the board
    int UnselectAll( const TOOL_EVENT& aEvent );

    /// Change the selection mode
    int SetSelectRect( const TOOL_EVENT& aEvent );
    int SetSelectPoly( const TOOL_EVENT& aEvent );

    /**
     * Handles drawing a selection box that allows multiple items to be selected simultaneously.
     *
     * @return true if the operation was canceled (i.e. a CancelEvent was received).
     */
    int SelectRectArea( const TOOL_EVENT& aEvent );

    /**
     * Drive the rectangle drag-selection loop from another tool's event loop.
     *
     * Wait() suspends the coroutine of the tool it is invoked on, so a tool that owns the
     * event stream must pump this loop itself rather than call SelectRectArea().
     *
     * @param aTool is the tool currently owning the event stream.
     * @param aPreview is called with the box each time it changes.
     * @return true if the operation was canceled (i.e. a CancelEvent was received).
     */
    bool DragSelectionArea( TOOL_INTERACTIVE& aTool, AREA_PREVIEW aPreview = nullptr );

    /**
     * Handles drawing a lasso selection area that allows multiple items to be selected
     * simultaneously.
     *
     * @return true if the operation was canceled (i.e. a CancelEvent was received).
     */
    int SelectPolyArea( const TOOL_EVENT& aEvent );

    /**
     * The items a click at aWhere would consider, best first.
     *
     * Runs the same guide, filters and heuristics as selectPoint() but changes nothing, so a
     * tool that shows what a click would take cannot drift from what it does.
     *
     * @param aWhere is the point to test, in board coordinates.
     * @param aClientFilter narrows the candidates before the heuristics run.
     */
    std::vector<BOARD_ITEM*> CollectPoint( const VECTOR2I& aWhere, CLIENT_SELECTION_FILTER aClientFilter = nullptr );

    /**
     * The items a drag over aArea would take, in the order SelectMultiple() would take them.
     *
     * Splitting this out keeps a live drag preview honest: whatever shows this way is what the
     * mouse-up actually selects, however the group, pad and hierarchy filters fall.
     */
    std::vector<BOARD_ITEM*> CollectMultiple( KIGFX::PREVIEW::SELECTION_AREA& aArea );

    /**
     * Selects multiple PCB items within a specified area.
     */
    void SelectMultiple( KIGFX::PREVIEW::SELECTION_AREA& aArea, bool aSubtractive = false, bool aExclusiveOr = false );

    /**
     * Take necessary actions to mark an item as found.
     *
     * @param aItem The item that was found and needs to be highlighted/focused/etc.
     */
    void FindItem( BOARD_ITEM* aItem );

    /**
     * Take necessary action mark an item as selected.
     *
     * @param aItem The item to be selected.
     */
    void select( EDA_ITEM* aItem ) override;

    /**
     * @return true if an item fulfills conditions to be selected.
     */
    bool Selectable( const BOARD_ITEM* aItem, bool checkVisibilityOnly = false ) const;

    /**
     * Return the layers of @a aVisibleLayers which are actually shown.
     *
     * BOARD::GetVisibleLayers() keeps its bits for layers the board does not enable, so a layer
     * the Appearance panel never offered still reads back as visible.  Masking with the enabled
     * layers gives the same answer BOARD::IsLayerVisible() gives for a single layer.
     *
     * @param aVisibleLayers is the raw visible layer set.
     * @param aEnabledLayers is the set of layers enabled on the board.
     */
    static LSET resolveVisibleLayers( const LSET& aVisibleLayers, const LSET& aEnabledLayers );

    /**
     * @return true if @a aPad is drawn on at least one shown layer.
     *
     * @param aPad is the #PAD to test for visibility.
     * @param aVisibleLayers is the shown layer set, as returned by resolveVisibleLayers().
     */
    static bool isPadVisible( const PAD& aPad, const LSET& aVisibleLayers );

    /**
     * Select all items with the given net code.
     *
     * @param aNetCode is the target net to select
     * @param aSelect is true to add the items to the selection, false to remove them (deselect)
     */
    void SelectAllItemsOnNet( int aNetCode, bool aSelect = true );

    /**
     * Try to guess best selection candidates in case multiple items are clicked, by doing
     * some brain-dead heuristics.
     *
     * @param aCollector [in, out] The collector that has a list of items to be narrowed.
     * @param aWhere The selection point to consider.
     */
    void GuessSelectionCandidates( GENERAL_COLLECTOR& aCollector, const VECTOR2I& aWhere ) const;

    /**
     * Rebuild the selection from the EDA_ITEMs' selection flags.
     *
     * Commonly called after rolling back an undo state to make sure there aren't any stale
     * pointers.
     */
    void RebuildSelection();

    PCB_SELECTION_FILTER_OPTIONS& GetFilter() { return m_filter; }

    /// Set up handlers for various events.
    void setTransitions() override;

    /// Zoom the screen to center and fit the current selection.
    void zoomFitSelection();

    /// Zoom the screen to fit the bounding box for cross probing/selection sync.
    void ZoomFitCrossProbeBBox( const BOX2I& bbox );

    /**
     * Select what the schematic editor sent, as its sync says: zoom, center and dim as the plan says, and not as the
     * editor's own cross-probing options do.
     *
     * @param aItems are the items to select.
     * @param aWithNets is true to select their connected tracks as well.
     * @param aPlan is what Cross Probe or Cross Select Mode asks of the receiver.
     */
    void SyncSelectionWithPlan( const std::vector<BOARD_ITEM*>& aItems, bool aWithNets,
                                const SELECTION_SYNC_PLAN& aPlan );

    /**
     * Enter the group at the head of the current selection.
     */
    void EnterGroup() override;

    /**
     * Leave the currently-entered group.
     *
     * @param aSelectGroup [optional] Select the group after leaving.
     */
    void ExitGroup( bool aSelectGroup = false ) override;

    /**
     * @return the currently-entered group.
     */
    PCB_GROUP* GetEnteredGroup() { return m_enteredGroup; }

    /**
     * Tell the painter whether items outside the entered group should be dimmed, and recolour
     * the board if that changed.
     */
    void SetGroupEditModeActive( bool aActive );

    PCB_LAYER_ID GetActiveLayer() { return m_frame->GetActiveLayer(); }

    enum STOP_CONDITION
    {
        /**
         * Stop at any place where more than two traces meet.
         *
         * Because vias are also traces, this makes selection stop at a via if there is a trace
         * on another layer as well, but a via with only one connection will be selected.
         */
        STOP_AT_JUNCTION,

        /** Stop when reaching a segment (next track/arc/via). */
        STOP_AT_SEGMENT,

        /** Stop when reaching a pad. */
        STOP_AT_PAD,

        /** Select the entire net. */
        STOP_NEVER,

        /**
         * Select Next's route: through every pad, junction and via where a track continues, and so to the pads and
         * pours where none does. As STOP_NEVER, except that a track which ends anywhere inside a pad goes on from the
         * pad, and a pad or via which the selection filter leaves out does not end the route.
         */
        STOP_AT_ROUTE_END
    };

    /**
     * Select connected tracks and vias.
     *
     * @param aStartItems
     * @param aStopCondition Indicates where to stop selecting more items.
     */
    void selectAllConnectedTracks( const std::vector<BOARD_CONNECTED_ITEM*>& aStartItems,
                                   STOP_CONDITION                            aStopCondition );

    /**
     * Select Next, Tab idle in the Altium-style keys (R20, #521, #1095, #1101): one press a stage, in a cycle, as
     * Altium's Select Next does. From the copper selected when the cycle began, the first press selects every track and
     * via of its route (STOP_AT_ROUTE_END), the second adds the route's pads and the pours its tracks and vias touch,
     * the third drops those pours, and the fourth returns to the selection the cycle began with. A stage that changes
     * nothing is passed over. A selection changed between presses begins a new cycle from it. Nothing is picked at the
     * cursor, and with no copper selected nothing happens. The whole net is Select/Expand Connection's last stage, not
     * this.
     *
     * @return true if the selection changed.
     */
    bool SelectNextConnected();

    /**
     * Turn off the locked item filter for as long as it is in scope.
     *
     * A lock protects an item where it sits on this board. Items that an append or a paste is
     * still placing have no such position yet, so their locks, which describe the source they
     * came from, must not block the placement.
     */
    class SCOPED_LOCK_FILTER_SUPPRESSION
    {
    public:
        SCOPED_LOCK_FILTER_SUPPRESSION( PCB_SELECTION_TOOL* aTool ) :
                m_tool( aTool )
        {
            if( m_tool )
                m_tool->m_suppressLockFilter = true;
        }

        ~SCOPED_LOCK_FILTER_SUPPRESSION()
        {
            if( m_tool )
                m_tool->m_suppressLockFilter = false;
        }

        SCOPED_LOCK_FILTER_SUPPRESSION( const SCOPED_LOCK_FILTER_SUPPRESSION& ) = delete;
        SCOPED_LOCK_FILTER_SUPPRESSION& operator=( const SCOPED_LOCK_FILTER_SUPPRESSION& ) = delete;

    private:
        PCB_SELECTION_TOOL* m_tool;
    };

    /**
     * In the PCB editor strip out any locked items unless the OverrideLocks checkbox is set.
     */
    void FilterCollectorForLockedItems( GENERAL_COLLECTOR& aCollector );

    /**
     * @return true if a locked descendant should pin aItem in place.  Locked items inside a
     * footprint move rigidly with it, so only descendants outside a parent footprint count
     * (group members, see issue 6841).
     */
    static bool HasLockedDescendant( const BOARD_ITEM& aItem );

    /**
     * True if an item may be selected by connection expansion.
     *
     * While @a aEnteredGroup is entered, @a aItem qualifies only if it is within that group's scope.
     * Otherwise, it qualifies if it belongs to no group, or if its parent group is a generator
     * that opts in through PCB_GENERATOR::IsSelectableAsConnected().
     */
    static bool itemIsSelectableAsConnected( const BOARD_ITEM& aItem, const PCB_GROUP* aEnteredGroup,
                                             bool aIsFootprintEditor );

    /**
     * True if the Render tab's Footprints Front/Back switches leave aItem drawn, mirroring the
     * ViewGetLOD() overrides that implement them (25416).
     */
    static bool isOnVisibleFootprintSide( const BOARD_ITEM& aItem, bool aFrontVisible, bool aBackVisible,
                                          bool aIsFootprintEditor );

    /**
     * If the most recent FilterCollectorForLockedItems call filtered a locked item, show an
     * InfoBar warning prompting the user to enable Override locks and return true.  The caller
     * should stop the action in that case.  Return false otherwise.
     */
    bool ReportFilteredLockedItems();

    /**
     * In general we don't want to select both a parent and any of it's children.  This includes
     * both footprints and their items, and groups and their members.
     */
    void FilterCollectorForHierarchy( GENERAL_COLLECTOR& aCollector, bool aMultiselect ) const;

    /**
     * Check the "allow free pads" setting and if disabled, replace any pads in the collector
     * with their parent footprints.
     */
    void FilterCollectorForFreePads( GENERAL_COLLECTOR& aCollector, bool aForcePromotion = false ) const;

    /**
     * Promote any table cell selections to the whole table.
     */
    void FilterCollectorForTableCells( GENERAL_COLLECTOR& aCollector ) const;

    /**
     * Drop any PCB_MARKERs from the collector.
     */
    void FilterCollectorForMarkers( GENERAL_COLLECTOR& aCollector ) const;

    /**
     * Apply the SELECTION_FITLER_OPTIONS to the collector.
     */
    void FilterCollectedItems( GENERAL_COLLECTOR& aCollector, bool aMultiSelect,
                               PCB_SELECTION_FILTER_OPTIONS* aRejected = nullptr );

    /**
     * Drop footprints that are not directly selected
     */
    void FilterCollectorForFootprints( GENERAL_COLLECTOR& aCollector, const VECTOR2I& aWhere ) const;

    /**
     * @return true if the given point is contained in any of selected items' bounding boxes.
     */
    bool SelectionContains( const VECTOR2I& aPoint ) const;

    SELECTION_MODE GetSelectionMode() const { return m_selectionMode; }

protected:
    EDA_ITEM*   resolveMemoryItem( const KIID& aId ) override;
    const void* memoryDocument() override;
    void        maskMemoryItems( const EDA_ITEMS* aItems ) override;

public:
    void DimAllBut( const EDA_ITEMS& aItems, double aKeepFraction ) override;

protected:
    void applyItemMask( const EDA_ITEMS* aItems, double aKeepFraction );


    KIGFX::PCB_VIEW* view() const { return static_cast<KIGFX::PCB_VIEW*>( getView() ); }

    KIGFX::VIEW_CONTROLS* controls() const { return getViewControls(); }

    PCB_BASE_FRAME* frame() const { return getEditFrame<PCB_BASE_FRAME>(); }

    PCB_BASE_EDIT_FRAME* editFrame() const { return getEditFrame<PCB_BASE_EDIT_FRAME>(); }

    BOARD* board() const { return getModel<BOARD>(); }

    PCB_DRAW_PANEL_GAL* canvas() const { return static_cast<PCB_DRAW_PANEL_GAL*>( frame()->GetCanvas() ); }

    virtual bool ctrlClickHighlights() override;

    SELECTION& selection() override { return m_selection; }

private:
    /**
     * Select the generated table row under a point, when the table itself is what is selected.
     */
    bool selectGeneratedTableRow( const VECTOR2I& aPosition );

    /// True when a selection mode switch must keep the point editor's block handles alive.
    bool keepsBlockHandles() const;

    /**
     * Select an item pointed by the parameter \a aWhere.
     *
     * If there is more than one item at that place, a plain click takes the first in click order, and a repeated
     * one at the same spot takes the next down. A menu to choose from is displayed only when m_skip_heuristics asks
     * for one.
     *
     * @param aWhere is the place where the item should be selected.
     * @param aOnDrag indicates whether a drag operation is being performed.
     * @param aSelectionCancelledFlag allows the function to inform its caller that a selection
     *                                was canceled (for instance, by clicking outside of the
     *                                disambiguation menu).
     * @param aClientFilter a callback to allow tool- or action-specific filtering.
     * @param aDoesCycle true when the click takes its turn in stepping down the items at one spot. When false, it
     *                   takes the first item and leaves the cycle as it was.
     * @return whether or not the selection is empty.
     */
    bool selectPoint( const VECTOR2I& aWhere, bool aOnDrag = false, bool* aSelectionCancelledFlag = nullptr,
                      CLIENT_SELECTION_FILTER aClientFilter = nullptr, bool aDoesCycle = true );

    /// What one point collection needs beyond the point, and the one count it reports back.
    struct POINT_COLLECT
    {
        bool                          m_OnDrag = false;        ///< Locked items cannot be dragged.
        bool                          m_SelectedOnly = false;  ///< Subtracting takes only selected.
        PCB_SELECTION_FILTER_OPTIONS* m_Rejected = nullptr;    ///< What the Selection Filter took.
        size_t                        m_PreFilterCount = 0;    ///< Count before that filter, out.
        bool                          m_OrderForClick = false; ///< Order for cycling, not the heuristics.
    };

    /**
     * Collect the items at aWhere and narrow them the way a click does.
     *
     * Shared by selectPoint() and CollectPoint() so that what a hover shows and what a click
     * takes cannot drift apart.
     *
     * @param aWhere is the point to test, in board coordinates.
     * @param aCollector receives the surviving candidates, best first.
     * @param aGuide is the guide the collector reads while it collects and afterwards (GetGuide()). The collector
     *               keeps only a pointer to it, so the caller owns it and it must outlive every use of the collector.
     * @param aOptions carries the caller's variations and returns the pre-filter count.
     * @param aClientFilter narrows the candidates before the heuristics run.
     * @return false if the disambiguation heuristics threw.
     */
    bool collectAtPoint( const VECTOR2I& aWhere, GENERAL_COLLECTOR& aCollector, const GENERAL_COLLECTORS_GUIDE& aGuide,
                         POINT_COLLECT& aOptions, CLIENT_SELECTION_FILTER aClientFilter );

    /// The guide a point pick collects with: the frame's guide, ignoring zone fills when they are not shown.
    GENERAL_COLLECTORS_GUIDE getPointCollectorsGuide() const;

    /**
     * Select an item under the cursor unless there is something already selected.
     *
     * @param aForceSelect [optional] Forces an item to be selected even if there is already a
     *                     selection.
     * @param aClientFilter A callback to allow tool- or action-specific filtering.
     * @return whether or not the selection is empty.
     */
    bool selectCursor( bool aForceSelect = false, CLIENT_SELECTION_FILTER aClientFilter = nullptr );

    bool selectTableCells( PCB_TABLE* aTable );

    /**
     * Mark the existing selection state of table cells so that drag- and
     * shift-click range selection can preserve previously-selected cells.
     */
    void initializeTableCellSelectionState( PCB_TABLE* aTable );

    /**
     * Select table cells contained within the rectangle defined by two corner points,
     * combining the result with the prior selection state (recorded by
     * initializeTableCellSelectionState) according to the current modifier keys.
     */
    void selectCellsBetween( const VECTOR2D& aStart, const VECTOR2D& aEnd, PCB_TABLE* aTable );

    /**
     * If the current selection holds one or more cells from a single PCB_TABLE and the
     * cursor is over another cell in that same table, extend the selection to cover the
     * rectangular range between the original anchor cell and the cell under @p aPosition.
     *
     * @return true if a range selection was performed; false if the caller should fall
     *         back to a normal point selection.
     */
    bool extendTableCellSelectionTo( const VECTOR2I& aPosition );

    /**
     * When the user Ctrl-clicks inside a PCB_TABLE whose cells are already in the selection,
     * toggle that cell into or out of the selection instead of triggering the net-highlight
     * action.  Matches eeschema's table behaviour and mirrors eeschema 10.0.1, where Ctrl-
     * (then Shift-) click could be used to build a discontinuous cell selection.
     *
     * @return true if a toggle was performed; false if the caller should fall back to the
     *         usual Ctrl-click action (net highlight).
     */
    bool toggleTableCellSelection( const VECTOR2I& aPosition );

    /**
     * Collect PCB_TABLECELL items at @p aPosition into @p aCollector, scoped to either
     * the active footprint (in the footprint editor) or the full board.
     *
     * @param aGuide is kept by pointer in @p aCollector, so the caller owns it and it must outlive the collector's use.
     */
    void collectTableCellsAt( const VECTOR2I& aPosition, GENERAL_COLLECTOR& aCollector,
                              const GENERAL_COLLECTORS_GUIDE& aGuide );

    /**
     * @return the single PCB_TABLECELL in the current selection, or nullptr if the
     *         selection is empty, has more than one item, or holds something else.
     */
    PCB_TABLECELL* singleSelectedCell() const;

    /**
     * Handle disambiguation actions including displaying the menu.
     */
    int disambiguateCursor( const TOOL_EVENT& aEvent );

    /**
     * Expand the current connected-item selection to the next boundary (junctions, pads, or all)
     */
    int expandConnection( const TOOL_EVENT& aEvent );

    /// Select Next: SelectNextConnected()
    int selectNext( const TOOL_EVENT& aEvent );

    /// Select Next's stages, one a press: the route, its pads and pours, the pours dropped, and back to the start
    bool selectNextStage( int aStage );

    /// Adds to a selection of a route's tracks and vias its pads and the pours those tracks and vias touch
    void selectRoutePadsAndPours();

    /// The selected items' ids, which tell Select Next whether the selection changed since its last press
    std::set<KIID> selectedIds() const;

    /**
     * Widen the selection's copper to the first boundary that adds to it: its junctions, then its pads, then its whole
     * net. Nothing is taken from the selection.
     *
     * @param aInitialCount the number of selected items a stage must exceed to count.
     * @return true if the selection grew.
     */
    bool widenConnection( unsigned aInitialCount );

    /// The copper a widening or Select Next starts from: each selected connected item, a footprint's pads and a
    /// generator's copper, with their walk flags cleared
    std::vector<BOARD_CONNECTED_ITEM*> connectedStartItems();

    /// How many selected items are copper or footprints, which a widening starts from
    unsigned selectedConnectedCount() const;

    /**
     * Unroute the selected board connected items.
     */
    int unrouteSelected( const TOOL_EVENT& aEvent );

    /**
     * Unroute the selected track connected item.
     */
    int unrouteSegment( const TOOL_EVENT& aEvent );

    /**
     * Edit > Select and DeSelect: run the command of the event's action (see PCB_SELECT_SCOPES).
     */
    int selectByScope( const TOOL_EVENT& aEvent );

    /// Select \a aItems (those the filter and the layer visibility allow) or deselect them
    void applyScope( const std::vector<BOARD_ITEM*>& aItems, bool aIsSelect );

    /// Select what is not selected and deselect what is, over every object that can be selected
    void toggleSelectionOfAll();

    /**
     * Pick an area, a line or a lasso with the mouse, then select or deselect what it covers: two clicks (or a drag)
     * for a rectangle or a line, a drag for a lasso. A right click or Escape ends it, with nothing changed.
     */
    int pickRegion( const TOOL_EVENT& aEvent, SELECT_SCOPE aScope, bool aIsSelect );

    /**
     * Prompt for objects and select the copper connected to each, until a right click or Escape.
     */
    int pickConnectedCopper( const TOOL_EVENT& aEvent );

    /**
     * Select all copper connections belonging to the same net(s) as the items in the selection.
     */
    int selectNet( const TOOL_EVENT& aEvent );

    /**
     * Select all copper connections belonging to every net in the selected item's net chain.
     */
    int selectNetChain( const TOOL_EVENT& aEvent );

    /**
     * Select nearest unconnected footprints on same net as selected items.
     */
    int selectUnconnected( const TOOL_EVENT& aEvent );

    /**
     * Select and move other nearest footprint unconnected on same net as selected items.
     */
    int grabUnconnected( const TOOL_EVENT& aEvent );

    /**
     * Select all non-closed shapes that are graphically connected to the given start items.
     *
     * @param aStartItems is a list of one or more non-closed shapes
     */
    void selectAllConnectedShapes( const std::vector<PCB_SHAPE*>& aStartItems );

    /**
     * @return true if the given item is an open PCB_SHAPE on a non-copper layer
     */
    bool isExpandableGraphicShape( const EDA_ITEM* aItem ) const;

    /*
     * Select tracks and vias connected to specified board items.
     */
    void selectConnections( const std::vector<BOARD_ITEM*>& aItems );

    /**
     * Select all items with the given sheet timestamp/UUID name (the sheet path).
     *
     * The path of the root sheet is "/".
     */
    void selectAllItemsOnSheet( wxString& aSheetPath );

    /// Select all footprints belonging to same sheet, from Eeschema using cross-probing.
    int selectSheetContents( const TOOL_EVENT& aEvent );

    /// Select all footprints belonging to same hierarchical sheet as the selected footprint
    /// (same sheet path).
    int selectSameSheet( const TOOL_EVENT& aEvent );

    /// Set selection to items passed by parameter and connected nets (optionally).
    /// Zooms to fit, if enabled
    int  syncSelection( const TOOL_EVENT& aEvent );
    int  syncSelectionWithNets( const TOOL_EVENT& aEvent );
    void doSyncSelection( const std::vector<BOARD_ITEM*>& aItems, bool aWithNets,
                          const SELECTION_SYNC_PLAN* aPlan = nullptr );

    /// Invoke filter dialog and modify current selection
    int filterSelection( const TOOL_EVENT& aEvent );

    /// Return true if the given item passes the current SELECTION_FILTER_OPTIONS.
    bool itemPassesFilter( BOARD_ITEM* aItem, bool aMultiSelect, PCB_SELECTION_FILTER_OPTIONS* aRejected = nullptr );

    /**
     * Take necessary action mark an item as unselected.
     *
     * @param aItem is an item to be unselected.
     */
    void unselect( EDA_ITEM* aItem ) override;

    /**
     * Highlight the item visually.
     *
     * @param aItem The item to be highlighted.
     * @param aHighlightMode Either SELECTED or BRIGHTENED
     * @param aGroup [optional A group to add the item to.
     */
    void highlight( EDA_ITEM* aItem, int aHighlightMode, SELECTION* aGroup = nullptr ) override;

    /**
     * Unhighlight the item visually.
     *
     * @param aItem The item to be highlighted.
     * @param aHighlightMode Either SELECTED or BRIGHTENED
     * @param aGroup [optional] A group to remove the item from.
     */
    void unhighlight( EDA_ITEM* aItem, int aHighlightMode, SELECTION* aGroup = nullptr ) override;

    /**
     * @return the distance from \a aWhere to \a aItem, up to and including \a aMaxDistance.
     */
    int hitTestDistance( const VECTOR2I& aWhere, BOARD_ITEM* aItem, int aMaxDistance ) const;

    /**
     * Narrow aCollector to what lies under aWhere and put it in click order (CLICK_CANDIDATES::Order()).
     */
    void orderForClick( const VECTOR2I& aWhere, GENERAL_COLLECTOR& aCollector ) const;

    /// Where the last click landed and which candidate it took, for cycling on a repeated click.
    CLICK_CYCLE m_clickCycle;

    /**
     * Event handler to update the selection VIEW_ITEM.
     */
    int updateSelection( const TOOL_EVENT& aEvent );

    void pruneObscuredSelectionCandidates( GENERAL_COLLECTOR& aCollector ) const;

    const GENERAL_COLLECTORS_GUIDE getCollectorsGuide() const;

private:
    /// The tree menu shown on a right-click in the board editor, or null in the footprint editor and the viewers.
    CONDITIONAL_MENU* idleContextMenu();

    void highlightInternal( EDA_ITEM* aItem, int aHighlightMode, bool aUsingOverlay );

    void unhighlightInternal( EDA_ITEM* aItem, int aHighlightMode, bool aUsingOverlay );

private:
    PCB_BASE_FRAME* m_frame; ///< Pointer to the parent frame
    bool            m_isFootprintEditor;

    PCB_SELECTION m_selection; ///< Current state of selection

    PCB_SELECTION m_blockedSelection; ///< Empty selection returned when locked items block an action,
                                      ///<   real selection stays intact

    PCB_SELECTION_FILTER_OPTIONS m_filter;

    PCB_GROUP*        m_enteredGroup;        ///< If non-null, selections are limited to members of this group
    KIGFX::VIEW_GROUP m_enteredGroupOverlay; ///< Overlay for the entered group's frame.

    SELECTION_MODE m_selectionMode;                  ///< Current selection mode
    bool           m_isCommandJustCancelled = false; ///< a Select or DeSelect command ended on a cancel

    bool m_lockedItemsFiltered;
    bool m_suppressLockFilter;

    PCB_TABLECELL* m_previousFirstCell; ///< Anchor cell for shift+click range selection in a PCB_TABLE.

    /// Select Next's cycle: the selection it began with, the stage its last press reached (0 before the first), and
    /// the selection that press left, so a selection changed in between begins a new cycle
    struct SELECT_NEXT_CYCLE
    {
        std::vector<KIID> start;
        int               stage = 0;
        std::set<KIID>    left;
    };

    SELECT_NEXT_CYCLE m_selectNextCycle;

    class PRIV; ///< Private state (opaque pointer/compilation firewall)
    std::unique_ptr<PRIV> m_priv;

    /// The idle context menu, made from its tree the first time it is shown.
    std::unique_ptr<CONDITIONAL_MENU> m_idleContextMenu;
};

#endif /* PCB_SELECTION_TOOL_H */

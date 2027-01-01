/*
 * KiRouter - a push-and-(sometimes-)shove PCB router
 *
 * Copyright (C) 2013-2017 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * Author: Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
 * Author: Maciej Suminski <maciej.suminski@cern.ch>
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

#ifndef __ROUTER_TOOL_H
#define __ROUTER_TOOL_H

#include <memory>
#include <optional>
#include <vector>

#include "pns_tool_base.h"
#include <board_design_settings.h>
#include <core/minoptmax.h>

#include "route_length_rules.h"

#include "via_type_choice.h"

class CENTER_BREAK_HANDLE_ITEM;

class BOARD_CONNECTED_ITEM;
class NETINFO_ITEM;
class PCB_SELECTION_TOOL;
class PCB_VIA;


/**
 * What PCB_ACTIONS::routerInlineDrag carries, in place of its int mode, when the mouse pressed on a selection made
 * before the press: a press there on a track's center handle breaks the track (#1086). Every other drag carries the
 * mode alone and slides: a key, a menu, or a press that itself selected the track.
 */
struct INLINE_DRAG_PRESS
{
    int      m_Mode;  ///< PNS::DRAG_MODE flags
    VECTOR2I m_Press; ///< where the button went down, in board units, not where the pointer is now
};


// A stacked drop armed during a route, expanded into a stack when the route finishes.
struct PENDING_STACK_EXPANSION
{
    PCB_LAYER_ID     m_Start;
    PCB_LAYER_ID     m_End;
    int              m_Net;
    VIA_STACK_PRESET m_Preset;

    std::optional<VECTOR2I> m_Pos;
};


/**
 * Preset a route's stacked drop wants for @a aVia, or nullptr when the via is not one of
 * them. Vias in @a aPreRoute already existed, so the route did not create them.
 */
const VIA_STACK_PRESET* MatchPendingStackExpansion( PCB_VIA* aVia, const std::set<KIID>& aPreRoute,
                                                    const std::vector<PENDING_STACK_EXPANSION>& aPending );


/**
 * Layer a microvia stack drop lands on when invoked on @a aCurrent. A preset places only from
 * its own terminals: the start layer runs the span, the end layer runs it back.
 * UNDEFINED_LAYER anywhere else.
 */
PCB_LAYER_ID ViaStackTargetLayer( PCB_LAYER_ID aStart, PCB_LAYER_ID aEnd, PCB_LAYER_ID aCurrent );


class ROUTER_TOOL : public PNS::TOOL_BASE
{
public:
    ROUTER_TOOL();
    ~ROUTER_TOOL();

    bool Init() override;
    void Reset( RESET_REASON aReason ) override;

    int MainLoop( const TOOL_EVENT& aEvent );
    int RouteSelected( const TOOL_EVENT& aEvent );
    int OptimizeSelected( const TOOL_EVENT& aEvent );

    /// Retrace Selected (R8, #522): ROUTER::RetraceSegments on the selected tracks, the refused ones left selected
    int RetraceSelected( const TOOL_EVENT& aEvent );
    int SpreadTracks( const TOOL_EVENT& aEvent );

    int  InlineBreakTrack( const TOOL_EVENT& aEvent );
    bool CanInlineDrag();

    /**
     * Shows or hides the center handle's dot by the selection and the mouse settings. It only touches the view, so it
     * may be called at any time, during a route or a drag too.
     */
    void RefreshCenterBreakHandle();
    int  InlineDrag( const TOOL_EVENT& aEvent );

    int SelectCopperLayerPair( const TOOL_EVENT& aEvent );
    int DpDimensionsDialog( const TOOL_EVENT& aEvent );
    int SettingsDialog( const TOOL_EVENT& aEvent );
    int ChangeRouterMode( const TOOL_EVENT& aEvent );
    int CycleRouterMode( const TOOL_EVENT& aEvent );

    /// Flip the look-ahead for the session, and the removal of loops (note, #routing)
    int ToggleLookAhead( const TOOL_EVENT& aEvent );
    int ToggleLoopRemoval( const TOOL_EVENT& aEvent );

    /// Show or hide the net length in the heads-up display, and step the optimizer effort: off, weak, strong
    /// (Altium-style note, #routing)
    int ToggleLengthGauge( const TOOL_EVENT& aEvent );
    int CycleGlossEffort( const TOOL_EVENT& aEvent );

    /// Subnet swapping: allow or forbid the change of target, and head for the next nearest unconnected item
    /// (Altium-style note, #routing)
    int ToggleSubnetSwapping( const TOOL_EVENT& aEvent );
    int SwapTargetSubnet( const TOOL_EVENT& aEvent );

    /// The differential pair's gap alone, and its width and gap together, through the sizes on offer (Altium-style
    /// note, #routing)
    int CycleDiffPairGap( const TOOL_EVENT& aEvent );
    int StepCornerRadius( const TOOL_EVENT& aEvent );
    int CycleDiffPairSizes( const TOOL_EVENT& aEvent );

    /// Pop up the track widths or the via sizes at the cursor
    int ShowTrackWidthMenu( const TOOL_EVENT& aEvent );
    int ShowViaSizeMenu( const TOOL_EVENT& aEvent );

    /// `6` (#528): the via on the cursor steps to the next via type its layer change allows; idle, a pair is routed
    int CycleViaType( const TOOL_EVENT& aEvent );

    /// `8` (#528): the via types the layer change allows, as a menu at the cursor; idle, a pair is tuned
    int ShowViaTypeMenu( const TOOL_EVENT& aEvent );
    int CustomTrackWidthDialog( const TOOL_EVENT& aEvent );

    PNS::PNS_MODE GetRouterMode();

    /**
     * Layer the next route must start on, used by the microvia stack handoff. One shot, so
     * only the primed resume is affected and a normal route start still follows the snap.
     */
    void SetViaStackResumeLayer( PCB_LAYER_ID aLayer ) { m_viaStackResumeLayer = aLayer; }

    /**
     * @brief Returns whether routing is currently active.
     *
     * @return True if actively routing, false if not routing or
     *         tool is activated and idle.
     */
    bool RoutingInProgress();

    void setTransitions() override;

    // A filter for narrowing a collection representing a simple corner
    // or a non-fanout-via to a single PCB_TRACK item.
    static void NeighboringSegmentFilter( const VECTOR2I& aPt, GENERAL_COLLECTOR& aCollector,
                                          PCB_SELECTION_TOOL* aSelTool );

    void UpdateMessagePanel();

private:
    /// Tell the heads-up display what the router is doing: its settings and sizes as they are now, or nothing once the
    /// route is over. Reads the router and keeps nothing of it.
    void updateHeadsUpRoute();

    /// Why the last Ctrl+click did not finish the route, for the routing line until the route moves on (#518)
    wxString m_routeNotice;

    /// Shift+R's cycle, or a conflict mode picked from the menu
    static bool isModeChange( const TOOL_EVENT& aEvent );

    /// Change the conflict mode as the event asks: a route in hand is laid again where the cursor is, and a drag of a
    /// track or via is started again from its origin and taken to the cursor (#515, #517)
    void applyModeChange( const TOOL_EVENT& aEvent );

    /**
     * Change the mode during a drag of a track or via, with the drag line and the sign of a rule broken. False when
     * the drag could not start again, which the caller ends as Esc ends it.
     */
    bool changeModeWhileDragging( const TOOL_EVENT& aEvent, bool aIsFreeAngle );

    /// Show the sign of a drag that breaks a rule in a mode that marks obstacles, as each move of the drag does
    void addDragViolationSign();

    /// Find the net's items on the board and the rules the tuner would take for it, and for a pair its other net (#519)
    void measureNetForHeadsUp( NETINFO_ITEM* aNet, bool aIsDiffPair );

    /**
     * Tell the heads-up display what the router's drag is doing: what it holds, its kind and mode, whether it can be
     * put down, and the dragged net's length as the drag has it now; or nothing when the router is not dragging.
     *
     * @param aIsFreeAngle the drag was started free-angle.
     */
    void updateHeadsUpDrag( bool aIsFreeAngle );

    /// Show the half of the track width menu that \a aPart (a TRACK_WIDTH_MENU::PART) names, at the cursor.
    void showTrackViaSizePopup( int aPart );

    /// The via types the via on the cursor can take for its layer change (#528, PossibleViaTypes())
    std::vector<VIATYPE> possibleViaTypes() const;

    /// The via on the cursor made @a aType, with the sizes the rules give that type, and the route laid again
    void setViaType( VIATYPE aType, const TOOL_EVENT& aEvent );

    /// The net being routed, or nullptr
    NETINFO_ITEM* routeNet() const;

    /// Whether \a aEvent is the click that attempts to finish the route (Ctrl+click under the Altium-style profile).
    bool isFinishClick( const TOOL_EVENT& aEvent ) const;

    void performRouting( VECTOR2D aStartPosition );
    void performDragging( int aMode = PNS::DM_ANY );
    void breakTrack();
    void restoreSelection( const PCB_SELECTION& aOriginalSelection );

    void handleCommonEvents( TOOL_EVENT& evt );
    int  handleLayerSwitch( const TOOL_EVENT& aEvent, bool aForceVia );
    int  handlePnSCornerModeChange( const TOOL_EVENT& aEvent );

    // Returns the board layer ID for the start layer of the router
    PCB_LAYER_ID getStartLayer( const PNS::ITEM* aItem );

    void switchLayerOnViaPlacement();
    void updateSizesAfterRouterEvent( int targetLayer, const VECTOR2I& aPos );

    int onLayerCommand( const TOOL_EVENT& aEvent );
    int onViaCommand( const TOOL_EVENT& aEvent );
    int onViaStackCommand( const TOOL_EVENT& aEvent );
    int onSpreadTracksSetDistance( const TOOL_EVENT& aEvent );
    int onSpreadTracksIncDecDistance( const TOOL_EVENT& aEvent, bool aInc );

    /// Build and commit a staggered via stack queued during routing (after the PNS world is gone).
    void commitPendingViaStack();

    /// Remember where the placer is about to leave the newest drop's via.
    void recordPendingStackViaPos();

    int onTrackViaSizeChanged( const TOOL_EVENT& aEvent );

    /// Shows the center handle of the one selected track, or of none, after the selection changed (#1086)
    int updateCenterBreakHandle( const TOOL_EVENT& aEvent );

    bool prepareInteractive( VECTOR2D aStartPosition );
    bool finishInteractive();
    void saveRouterDebugLog();

private:
    std::shared_ptr<ACTION_MENU> m_diffPairMenu;
    std::shared_ptr<ACTION_MENU> m_trackViaMenu;

    // These are in board layer ID format and must be converted to PNS layer ID format
    // when used with the PNS interface.
    PCB_LAYER_ID m_lastTargetLayer;
    PCB_LAYER_ID m_originalActiveLayer;
    PCB_LAYER_ID m_viaStackResumeLayer;

    /// The via on the cursor is Altium's key 2 via: the next click places it and the route stays on its layer
    bool m_viaStaysOnLayer;

    /// The layer change of the via last put on the cursor, for `6` and `8` (#528)
    std::optional<VIA_LAYER_CHANGE> m_viaLayerChange;

    /// The via type last chosen with `6` or `8`, for this board's later layer changes (#1109)
    VIA_TYPE_MEMORY m_chosenViaType;

    /// The next via's sizes the routing line names while no via is on the cursor (#1108)
    VIA_SIZES_CACHE m_headsUpViaSizes;

    /// The net length is said in the heads-up display's routing line; Shift+G while routing flips it, for the session
    bool m_isLengthGaugeShown = true;

    /// The dot on the center handle of the one selected straight track, where a press breaks it (#1086)
    std::unique_ptr<CENTER_BREAK_HANDLE_ITEM> m_centerBreakHandle;

    /// The net the heads-up display last measured, its items on the board and its rules: found once per net, not per
    /// move. A pair's other net and its items, and the pair's skew rule, beside it (#519).
    NETINFO_ITEM*                      m_measuredNet = nullptr;
    std::vector<BOARD_CONNECTED_ITEM*> m_measuredNetItems;
    long long                          m_measuredNetLength = 0; ///< the net on the board, as DRC measures it
    ROUTE_LENGTH_RULES                 m_measuredRules;
    NETINFO_ITEM*                      m_measuredCoupledNet = nullptr;
    std::vector<BOARD_CONNECTED_ITEM*> m_measuredCoupledItems;

    /// The net a drag holds and its length on the board before the drag, for the drag line: found once per drag
    NETINFO_ITEM* m_draggedNet = nullptr;
    long long     m_draggedNetLength = 0;

    /// Shift+A while routing: the route is finished as laid and the length tuner is started when the loop is left
    bool m_isHandingOverToTuner = false;

    bool m_inRouterTool; // Re-entrancy guard
    bool m_inRouteSelected;

    // A staggered via stack queued mid-route, committed after the PNS world is torn down.
    bool         m_pendingViaStack = false;
    VECTOR2I     m_pendingStackHead;
    PCB_LAYER_ID m_pendingStackStart = UNDEFINED_LAYER;
    PCB_LAYER_ID m_pendingStackEnd = UNDEFINED_LAYER;

    // Stacked drops armed during this route, expanded into stacks when the route finishes.
    std::vector<PENDING_STACK_EXPANSION> m_pendingStackedExpansions;

    bool m_stackDropAwaitingVia = false;

    // Vias already expandable when the first drop was armed; the route did not create these.
    std::set<KIID> m_preRouteExpandableVias;
};

#endif

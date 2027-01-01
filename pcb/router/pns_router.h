/*
 * KiRouter - a push-and-(sometimes-)shove PCB router
 *
 * Copyright (C) 2013-2014 CERN
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 * Author: Tomasz Wlostowski <tomasz.wlostowski@cern.ch>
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

#ifndef __PNS_ROUTER_H
#define __PNS_ROUTER_H

#include <chrono>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <math/box2.h>

#include "pns_move_deadline.h"
#include "pns_routing_settings.h"
#include "pns_sizes_settings.h"
#include "pns_node.h"

#include <layer_ids.h>


class NETCLASS;

namespace KIGFX
{

class VIEW;
class VIEW_GROUP;

} // namespace KIGFX

namespace PNS
{

class DEBUG_DECORATOR;
class NODE;
class DIFF_PAIR_PLACER;
class PLACEMENT_ALGO;
class LINE_PLACER;
class ITEM;
class ARC;
class LINE;
class SOLID;
class SEGMENT;
class JOINT;
class VIA;
class RULE_RESOLVER;
class SHOVE;
class DRAGGER;
class DRAG_ALGO;
class LOGGER;
class DIFF_PAIR;

enum ROUTER_MODE
{
    PNS_MODE_ROUTE_SINGLE = 1,
    PNS_MODE_ROUTE_DIFF_PAIR,
    PNS_MODE_TUNE_SINGLE,
    PNS_MODE_TUNE_DIFF_PAIR,
    PNS_MODE_TUNE_DIFF_PAIR_SKEW,
    PNS_MODE_SPREAD_TRACKS
};

enum DRAG_MODE
{
    DM_CORNER = 0x1,
    DM_SEGMENT = 0x2,
    DM_VIA = 0x4,
    DM_FREE_ANGLE = 0x8,
    DM_ARC = 0x10,
    DM_ANY = 0x17,
    DM_COMPONENT = 0x20,
    DM_BLOCK = 0x40,
    /// With DM_SEGMENT: a press on the center handle of a straight segment breaks it (Altium's "Break a track
    /// segment"): its ends stay, and a middle piece follows the cursor on two new 45-degree joints.
    DM_BREAK = 0x80
};
/**
 * ROUTER
 *
 * Main router class.
 */

class ROUTER_IFACE
{
public:
    ROUTER_IFACE() {};
    virtual ~ROUTER_IFACE() {};

    virtual void SyncWorld( NODE* aNode ) = 0;
    virtual void AddItem( ITEM* aItem ) = 0;
    virtual void UpdateItem( ITEM* aItem ) = 0;
    virtual void RemoveItem( ITEM* aItem ) = 0;
    virtual bool IsAnyLayerVisible( const PNS_LAYER_RANGE& aLayer ) const = 0;
    virtual bool IsItemVisible( const PNS::ITEM* aItem ) const = 0;
    virtual bool IsFlashedOnLayer( const PNS::ITEM* aItem, int aLayer ) const = 0;
    virtual bool IsFlashedOnLayer( const PNS::ITEM* aItem, const PNS_LAYER_RANGE& aLayer ) const = 0;
    virtual bool IsPNSCopperLayer( int aPNSLayer ) const = 0;
    virtual void DisplayItem( const ITEM* aItem, int aClearance, bool aEdit = false, int aFlags = 0 ) = 0;
    virtual void DisplayPathLine( const SHAPE_LINE_CHAIN& aLine, int aImportance ) = 0;
    virtual void DisplayRatline( const SHAPE_LINE_CHAIN& aRatline, NET_HANDLE aNetCode ) = 0;
    virtual void HideItem( ITEM* aItem ) = 0;
    virtual void Commit() = 0;
    virtual bool ImportSizes( SIZES_SETTINGS& aSizes, ITEM* aStartItem, NET_HANDLE aNet, VECTOR2D aStartPosition ) = 0;
    virtual int  StackupHeight( int aFirstLayer, int aSecondLayer ) const = 0;

    /**
     * The clearance the rules ask between the two vias of a differential pair, of the via type and layers in
     * @a aSizes, at @a aPosition: the largest on any layer the vias cross. The pair's own vias are not checked
     * against each other while routing, so their gap is the only place a clearance rule reaches them. 0 when no
     * rule answers.
     */
    virtual int DiffPairViaClearance( const SIZES_SETTINGS& aSizes [[maybe_unused]], NET_HANDLE aNetP [[maybe_unused]],
                                      NET_HANDLE      aNetN [[maybe_unused]],
                                      const VECTOR2I& aPosition [[maybe_unused]] ) const
    {
        return 0;
    }
    virtual void       EraseView() = 0;
    virtual int        GetNetCode( NET_HANDLE aNet ) const = 0;
    virtual wxString   GetNetName( PNS::NET_HANDLE aNet ) const = 0;
    virtual void       UpdateNet( NET_HANDLE aNet ) = 0;
    virtual NET_HANDLE GetOrphanedNetHandle() = 0;
    virtual PNS::NODE* GetWorld() const = 0;

    virtual RULE_RESOLVER*   GetRuleResolver() = 0;
    virtual DEBUG_DECORATOR* GetDebugDecorator() = 0;

    virtual long long int CalculateRoutedPathLength( const ITEM_SET& aLine, const SOLID* aStartPad,
                                                     const SOLID* aEndPad, const NETCLASS* aNetClass ) = 0;
    virtual int64_t       CalculateRoutedPathDelay( const ITEM_SET& aLine, const SOLID* aStartPad, const SOLID* aEndPad,
                                                    const NETCLASS* aNetClass ) = 0;
    virtual int64_t CalculateLengthForDelay( int64_t aDesiredDelay, int aWidth, bool aIsDiffPairCoupled,
                                             int aDiffPairCouplingGap, int aPNSLayer, const NETCLASS* aNetClass ) = 0;
    virtual int64_t CalculateDelayForShapeLineChain( const SHAPE_LINE_CHAIN& aShape, int aWidth,
                                                     bool aIsDiffPairCoupled, int aDiffPairCouplingGap, int aPNSLayer,
                                                     const NETCLASS* aNetClass ) = 0;
    virtual PCB_LAYER_ID GetBoardLayerFromPNSLayer( int aLayer ) const = 0;
    virtual int          GetPNSLayerFromBoardLayer( PCB_LAYER_ID aLayer ) const = 0;
    virtual bool         GetSignalAggregate( NET_HANDLE aNetP, NET_HANDLE aNetN, long long& aExtraLength,
                                             long long& aExtraDelay ) const = 0;

    virtual long long GetNetBoardLength( NET_HANDLE aNet [[maybe_unused]] ) const { return 0; }

    /**
     * Remove from @a aItems every item the board already joins to one of @a aJoined through
     * objects the router does not model, such as zones.
     */
    virtual void RemoveBoardConnected( const std::vector<const ITEM*>& aJoined [[maybe_unused]],
                                       std::set<ITEM*>&                aItems [[maybe_unused]] ) const
    {
    }

    /** Whether the fill of a copper zone of @a aItem's net touches it, which joins them on the board. */
    virtual bool TouchesZoneFill( const ITEM* aItem [[maybe_unused]] ) const { return false; }

    /** Copper zones are absent from NODE joints, so tail pruning must keep items that touch one. */
    virtual bool TouchesCopperZone( const ITEM* aItem [[maybe_unused]] ) const { return true; }

    /**
     * Return the layer span a via placed with @a aSizes occupies.  A through via always spans
     * the whole board; the layer pair only selects the span of blind, buried and micro vias.
     */
    PNS_LAYER_RANGE GetViaLayerRange( const SIZES_SETTINGS& aSizes ) const
    {
        if( aSizes.ViaType() == VIATYPE::THROUGH )
            return PNS_LAYER_RANGE( GetPNSLayerFromBoardLayer( F_Cu ), GetPNSLayerFromBoardLayer( B_Cu ) );

        return PNS_LAYER_RANGE( aSizes.GetLayerTop(), aSizes.GetLayerBottom() );
    }
};

/// What ROUTER::RetraceSegments did with the segments it was given (R8, #522)
struct RETRACE_RESULT
{
    /// Why a segment was left as it was
    enum class REFUSAL
    {
        LOCKED,     ///< it is locked
        ARC,        ///< it is an arc, or in a line with one: no arc-aware shove of a widened line yet
        PAIR_FOLDS, ///< in a differential pair whose members would fold at its new width and gap (#1094)
        MOVED,      ///< an earlier run's shove moved it, so it is not the segment that was given; run it again
        NO_ROOM     ///< no shove made the run legal where it is
    };

    int retracedRuns = 0;   ///< runs laid again at the width the rules give them
    int unchangedRuns = 0;  ///< runs already at that width
    int retracedPairs = 0;  ///< differential pairs laid again at the width and gap the rules give them (#1094)
    int unchangedPairs = 0; ///< differential pairs already at them

    /// The board items of the segments left as they were, and why.  Board items, not the router's: a router item may
    /// be replaced by the commit, a board item is updated.
    std::vector<std::pair<BOARD_ITEM*, REFUSAL>> refused;

    bool HasChanges() const { return retracedRuns > 0 || retracedPairs > 0; }
};

class ROUTER
{
public:
    enum RouterState
    {
        IDLE,
        DRAG_SEGMENT,
        DRAG_COMPONENT,
        ROUTE_TRACK
    };

public:
    ROUTER();
    ~ROUTER();

    void        SetInterface( ROUTER_IFACE* aIface );
    void        SetMode( ROUTER_MODE aMode );
    ROUTER_MODE Mode() const { return m_mode; }

    RouterState GetState() const { return m_state; }

    DRAG_ALGO* GetDragger() { return m_dragger.get(); }

    static ROUTER* GetInstance();

    void ClearWorld();
    void SyncWorld();

    bool RoutingInProgress() const;
    bool StartRouting( const VECTOR2I& aP, ITEM* aItem, int aLayer, const ITEM_SET& aAuxItems = ITEM_SET() );
    bool Move( const VECTOR2I& aP, ITEM* aItem );

    /**
     * Lay the route in hand again for the point, from its last fixed point, as a route started there would be: for a
     * change of mode to show without a mouse move (#515). A drag of a track or via is started again from where it was
     * started, in the mode now set, and taken to the point (#517). Nothing while neither is in hand.
     */
    bool LayRouteAgain( const VECTOR2I& aP, ITEM* aEndItem );
    /**
     * Ctrl+click: finish the route at its target, by a way round what is in the way if one is needed (R4, #518). On
     * failure the route is as it was and FailureReason() says why, one of FinishRefusal()'s texts.
     */
    bool Finish();

    /// Why a Ctrl+click did not finish the route
    enum class FINISH_REFUSAL
    {
        NO_TARGET,   ///< the net has nothing left to connect
        OTHER_LAYER, ///< the target is not on the layer being routed
        NO_WAY,      ///< every way was laid and none reached the target
        OUT_OF_TIME, ///< the search ran out of time before a way reached it
        NOT_FIXED    ///< a way reached it, and fixing it failed
    };

    /// The text said for each refusal, short enough for one row of the routing line
    static wxString FinishRefusal( FINISH_REFUSAL aWhy );

    /// Why a click on the route as laid is refused, where the placer can say; empty otherwise
    wxString FixRefusal() const;

    /// A test's say on each fix a Finish() is about to make: false refuses it.  Nothing else sets one.
    void SetFinishFixFilter( std::function<bool()> aFilter ) { m_finishFixFilter = std::move( aFilter ); }

    /// A test's own limit on a Finish()'s search, so that what it tries does not depend on the machine's speed
    void SetFinishTimeLimit( std::chrono::milliseconds aLimit ) { m_finishTimeLimit = aLimit; }

    /// How many ways the last Ctrl+click laid (each way laid again to be fixed counted too)
    int FinishWaysLaid() const { return m_finishWaysLaid; }

    /// How long Ctrl+click's search may run before it starts no more ways
    static constexpr std::chrono::milliseconds FINISH_TIME_LIMIT{ 300 };
    bool                                       ContinueFromEnd( ITEM** aNewStartItem );
    bool FixRoute( const VECTOR2I& aP, ITEM* aItem, bool aForceFinish, bool aForceCommit );
    void BreakSegmentOrArc( ITEM* aItem, const VECTOR2I& aP );

    /**
     * Retrace Selected (R8, #522): lay @a aSegments again at the width the rules give each of them now, shoving the
     * neighbors as the shove mode does.  Consecutive given segments of one line that take the same width are one run;
     * a segment that was not given keeps its width.  Each run is tried on its own branch and kept only if the shove
     * succeeds, leaves the run where it was, keeps it meeting what it met at each end, and leaves nothing it changed
     * colliding; a run that fails changes nothing, and a run an earlier run's shove moved is refused as moved.
     * Locked segments and arcs are refused.  A differential pair's member lays its whole pair again, both members at
     * the width and gap the rules give them (#1094, retracePair()).  Every kept run and pair goes into one commit, one
     * undo step; with none kept, nothing is committed.  Only while nothing is being routed or dragged.
     */
    RETRACE_RESULT RetraceSegments( const std::vector<LINKED_ITEM*>& aSegments );

    std::optional<VECTOR2I> UndoLastSegment();
    void                    CommitRouting();

    void GetUpdatedItems( std::vector<PNS::ITEM*>& aRemoved, std::vector<PNS::ITEM*>& aAdded,
                          std::vector<PNS::ITEM*>& aHeads );

    void DropUnfixedPart();
    void StopRouting();
    void ClearViewDecorations();

    NODE* GetWorld() const { return m_world.get(); }

    void FlipPosture();

    bool SwitchLayer( int layer );

    void ToggleViaPlacement();
    void SetOrthoMode( bool aEnable );

    void ToggleCornerMode();

    int                           GetCurrentLayer() const;
    const std::vector<NET_HANDLE> GetCurrentNets() const;

    LOGGER* Logger();

    RULE_RESOLVER* GetRuleResolver() const { return m_iface->GetRuleResolver(); }

    bool IsPlacingVia() const;

    const ITEM_SET QueryHoverItems( const VECTOR2I& aP, int aSlopRadius = 0 );

    bool StartDragging( const VECTOR2I& aP, ITEM* aItem, int aDragMode = DM_ANY );
    bool StartDragging( const VECTOR2I& aP, ITEM_SET aItems, int aDragMode = DM_COMPONENT );

    void SetIterLimit( int aX ) { m_iterLimit = aX; }
    int  GetIterLimit() const { return m_iterLimit; };

    ROUTING_SETTINGS& Settings() { return *m_settings; }

    void CommitRouting( NODE* aNode );

    /**
     * Applies stored settings.
     * @see Settings()
     */
    void UpdateSizes( const SIZES_SETTINGS& aSizes );

    /**
     * Changes routing settings to ones passed in the parameter.
     * @param aSettings are the new settings.
     */
    void LoadSettings( ROUTING_SETTINGS* aSettings ) { m_settings = aSettings; }

    SIZES_SETTINGS& Sizes() { return m_sizes; }

    void            SetFailureReason( const wxString& aReason ) { m_failureReason = aReason; }
    const wxString& FailureReason() const { return m_failureReason; }

    PLACEMENT_ALGO* Placer() { return m_placer.get(); }

    ROUTER_IFACE* GetInterface() const { return m_iface; }

    void         SetVisibleViewArea( const BOX2I& aExtents ) { m_visibleViewArea = aExtents; }
    const BOX2I& VisibleViewArea() const { return m_visibleViewArea; }

    std::vector<PNS::ITEM*> GetLastCommittedLeaderSegments();

    bool GetNearestRatnestAnchor( VECTOR2I& aOtherEnd, PNS_LAYER_RANGE& aOtherEndLayers, ITEM*& aOtherEndItem );

    /**
     * Subnet swapping (Altium's Shift+C and Shift+T): the route heads for the nearest unconnected item of its net, and
     * with swapping on, the target can be changed to the next nearest, as often as wanted, wrapping round. It is
     * the item the leading ratsnest line is drawn to and the one an attempt to finish routes to. Swapping is on
     * unless it is turned off, which also brings the nearest item back; a new route starts at the nearest.
     */
    bool IsSubnetSwappingEnabled() const { return m_isSubnetSwappingEnabled; }

    void SetSubnetSwappingEnabled( bool aEnabled )
    {
        m_isSubnetSwappingEnabled = aEnabled;

        if( !aEnabled )
            m_targetSubnetShift = 0;
    }

    /// Choose the next nearest unconnected item as the target; false when swapping is off
    bool SwapTargetSubnet()
    {
        if( !m_isSubnetSwappingEnabled )
            return false;

        m_targetSubnetShift++;
        return true;
    }

    /// 0 when the target is the nearest unconnected item
    int TargetSubnetRank() const { return m_isSubnetSwappingEnabled ? m_targetSubnetShift : 0; }

    /**
     * The deadline of the router's last step: a step is a call of Move(), FixRoute(), StartRouting(),
     * StartDragging(), SwitchLayer(), ToggleViaPlacement(), UpdateSizes(), FlipPosture() or UndoLastSegment(), and
     * every stage of it shares the time budget of the routing settings (ROUTING_SETTINGS::MoveTimeLimit()). Finish()
     * and ContinueFromEnd() are made of such steps, each with its own budget.
     */
    const MOVE_DEADLINE& StepDeadline() const { return m_stepDeadline; }


private:
    DEBUG_DECORATOR* dbg() const { return GetInterface()->GetDebugDecorator(); }

    /// Start a step of the router: its stages share one deadline, the routing settings' time budget from now
    MOVE_DEADLINE::SCOPE startStep();

    bool areWeLengthTuning() const;
    bool hasDiffPairMembers( const ITEM_SET& aItems ) const;

    /**
     * RetraceSegments()'s differential pair (#1094): both members of @a aSegment's pair laid again, whole, at the width
     * and gap the rules give them now, on a branch of @a aTop that becomes the new @a aTop; or, when that cannot be
     * made legal, the pair's given segments listed in @a aResult as left.  The members' segments go into @a aHandled.
     *
     * @return false when @a aSegment has no partner coupled beside it, so there is no gap to keep and it is retraced as
     *         a single track
     */
    bool retracePair( LINKED_ITEM* aSegment, NODE*& aTop, const std::set<LINKED_ITEM*>& aGiven,
                      std::set<LINKED_ITEM*>& aHandled, RETRACE_RESULT& aResult );

    bool movePlacing( const VECTOR2I& aP, ITEM* aItem );
    bool moveDragging( const VECTOR2I& aP, ITEM* aItem );

    /// Finish()'s search: the shortest of a few ways to the target that reach it and whose fix is accepted; else the
    /// route as it was
    bool finishByWayRound( const VECTOR2I& aTarget, ITEM* aTargetItem );

    void updateView( NODE* aNode, ITEM_SET& aCurrent, bool aDragging = false );

    // optHoverItem queryHoverItemEx(const VECTOR2I& aP);

    void markViolations( NODE* aNode, ITEM_SET& aCurrent, NODE::ITEM_VECTOR& aRemoved );
    bool isStartingPointRoutable( const VECTOR2I& aWhere, ITEM* aItem, int aLayer );


private:
    std::function<bool()>     m_finishFixFilter;                      ///< SetFinishFixFilter()
    std::chrono::milliseconds m_finishTimeLimit{ FINISH_TIME_LIMIT }; ///< SetFinishTimeLimit()

    BOX2I       m_visibleViewArea;
    RouterState m_state;

    bool m_isSubnetSwappingEnabled = true;
    int  m_targetSubnetShift = 0;

    std::unique_ptr<NODE> m_world;
    NODE*                 m_lastNode;

    std::unique_ptr<PLACEMENT_ALGO> m_placer;
    std::unique_ptr<DRAG_ALGO>      m_dragger;
    std::unique_ptr<SHOVE>          m_shove;
    std::vector<PNS::ITEM*>         m_leaderSegments;

    int m_finishWaysLaid = 0; ///< FinishWaysLaid()

    /// Where the drag in hand was started, what it holds and how, so that it can be started again (#517)
    VECTOR2I m_dragOrigin;
    ITEM_SET m_dragItems;
    int      m_dragMode = 0;

    ROUTER_IFACE* m_iface;

    int m_iterLimit;

    ROUTING_SETTINGS* m_settings;
    SIZES_SETTINGS    m_sizes;
    ROUTER_MODE       m_mode;
    LOGGER*           m_logger;

    wxString m_toolStatusbarName;
    wxString m_failureReason;

    MOVE_DEADLINE m_stepDeadline;
};

} // namespace PNS

#endif

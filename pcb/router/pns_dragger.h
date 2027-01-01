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

#ifndef __PNS_DRAGGER_H
#define __PNS_DRAGGER_H

#include <memory>
#include <optional>
#include <set>
#include <math/vector2d.h>

#include "pns_node.h"
#include "pns_via.h"
#include "pns_line.h"
#include "pns_drag_algo.h"
#include "pns_itemset.h"
#include "pns_layerset.h"
#include "pns_mouse_trail_tracer.h"

namespace PNS
{

class ROUTER;
class SHOVE;
class OPTIMIZER;

/**
 * DRAGGER
 *
 * Via, segment and corner dragging algorithm.
 */
class DRAGGER : public DRAG_ALGO
{
public:
    DRAGGER( ROUTER* aRouter );
    ~DRAGGER();

    /**
     * Function Start()
     *
     * Starts routing a single track at point aP, taking item aStartItem as anchor
     * (unless NULL). Returns true if a dragging operation has started.
     */
    virtual bool Start( const VECTOR2I& aP, ITEM_SET& aPrimitives ) override;

    /**
     * Function Drag()
     *
     * Drags the current segment/corner/via to the point aP.
     * @return true, if dragging finished with success.
     */
    bool Drag( const VECTOR2I& aP ) override;

    /**
     * Start a drag step that can be taken back (#628). Drag() runs in a step of its own when none is under way; a
     * caller that begins one can end it with CommitStep(), keeping the move, or RollbackStep(), leaving the drag as
     * it was before the step. One Drag() per step.
     */
    void BeginStep();

    /// End the step under way, keeping what it did.
    void CommitStep();

    /// End the step under way, leaving the drag as it was before it.
    void RollbackStep();

    /**
     * Function FixRoute()
     *
     * Checks if the result of current dragging operation is correct
     * and eventually commits it to the world.
     * @return true, if dragging finished with success.
     */
    bool FixRoute( bool aForceCommit ) override;

    /**
     * Function CurrentNode()
     *
     * Returns the most recent world state, including all
     * items changed due to dragging operation.
     */
    NODE* CurrentNode() const override;

    /**
     * Function CurrentNets()
     *
     * Returns the net(s) of currently routed track(s).
     */
    const std::vector<NET_HANDLE> CurrentNets() const override;

    /**
     * Function CurrentLayer()
     *
     * Returns the layer of currently routed track.
     */
    int CurrentLayer() const override { return m_draggedLine.Layer(); }

    const LINE& GetOriginalLine() { return m_draggedLine; }

    const LINE& GetLastDragSolution() { return m_lastDragSolution; }

    /**
     * Return true if \a aItem is a world item that moves with the drag: a link of the original
     * line, or the dragged via and the tracks attached to it.  Snapping to such an item pins the
     * cursor to its pre-drag position.
     */
    bool IsDragOrigin( const ITEM* aItem ) const;

    /**
     * Function Traces()
     *
     * Returns the set of dragged items.
     */
    const ITEM_SET Traces() override;

    void SetMode( PNS::DRAG_MODE aDragMode ) override;

    PNS::DRAG_MODE Mode() const override;

    /// The mode read when the drag started: a drag of one item keeps it to its end
    PNS_MODE CurrentMode() const override { return m_currentMode; }

    bool GetForceMarkObstaclesMode( bool* aDragStatus ) const override
    {
        *aDragStatus = m_dragStatus;
        return m_forceMarkObstaclesMode;
    }

    /// Whether this drag breaks the segment it began on (DM_BREAK), rather than sliding it
    bool IsBreak() const { return m_isBreak; }

    /**
     * Where a broken segment is split, as a share of its length from each end: the two points a quarter of the way
     * in. Measured from the screen in Altium Designer 21.7.2 on 2026-12-25, where the joints began at 23% and 27% of
     * the segment's length, a quarter within the reading's error.
     */
    static constexpr double BREAK_POINT_FRACTION = 0.25;

private:
    const ITEM_SET findViaFanoutByHandle( NODE* aNode, const VIA_HANDLE& handle );

    bool dragMarkObstacles( const VECTOR2I& aP );
    bool dragShove( const VECTOR2I& aP );
    bool dragWalkaround( const VECTOR2I& aP );
    /// The pads, vias and tracks of the dragged line's net which it would join at a point, its own segments aside
    std::set<const ITEM*> copperAt( const VECTOR2I& aPoint ) const;

    /// Whether dragging a corner of the dragged line could open its net: an end on copper of its net, or a corner
    /// which alone touches a pad, via or track
    bool isHeldCorner( int aIndex ) const;

    bool startDragSegment( const VECTOR2D& aP, SEGMENT* aSeg );

    /// Splits the segment of the dragged line at BREAK_POINT_FRACTION from each end and drags the middle piece
    bool startBreakSegment( SEGMENT* aSeg );

    /// The cursor's offset from the broken segment's line, held short of making the middle piece vanish: the point
    /// the middle piece is dragged to, or none while the cursor is on the line
    std::optional<VECTOR2I> breakTarget( const VECTOR2I& aP ) const;
    bool                    startDragArc( const VECTOR2D& aP, ARC* aArc );
    bool                    startDragVia( VIA* aVia );
    bool                    dragViaMarkObstacles( const VIA_HANDLE& aHandle, NODE* aNode, const VECTOR2I& aP );
    bool                    dragViaWalkaround( const VIA_HANDLE& aHandle, NODE* aNode, const VECTOR2I& aP );
    void                    optimizeAndUpdateDraggedLine( LINE& aDragged, const LINE& aOrig, const VECTOR2I& aP );
    bool                    propagateViaForces( NODE* node, std::set<VIA*>& vias );
    bool                    tryWalkaround( NODE* aNode, LINE& aOrig, LINE& aWalk );
    VVIA*                   checkVirtualVia( const VECTOR2D& aP, SEGMENT* aSeg );

    /// Drags to aP in the router's mode: shove, walk around, or highlight collisions.
    bool dragInMode( const VECTOR2I& aP );

    /// Whether the router's mode can drag the item where it was grabbed. Leaves the drag as it was.
    bool canDragAtGrabPoint();

    std::unique_ptr<SHOVE> makeShove();

    /// When the cursor is unreachable (e.g. inside a colliding hull), find the best
    /// anchor vertex to preserve through optimizer.
    VECTOR2I bestAnchorForPoint( const SHAPE_LINE_CHAIN& aLine, const VECTOR2I& aP ) const;

    /// Returns true if the vertex at aVertexIndex has a non-obtuse corner
    bool pointHasBadCorner( const SHAPE_LINE_CHAIN& aLine, int aVertexIndex ) const;


    VIA_HANDLE m_initialVia;
    VIA_HANDLE m_draggedVia;

    NODE*                  m_lastNode;
    NODE*                  m_preDragNode;
    int                    m_mode;
    LINE                   m_draggedLine;
    LINE                   m_lastDragSolution;
    std::unique_ptr<SHOVE> m_shove;
    int                    m_draggedSegmentIndex;
    bool                   m_dragStatus;
    PNS_MODE               m_currentMode;
    ITEM_SET               m_origViaConnections;
    VECTOR2I               m_grabPoint; ///< Where the drag started; decides the drag's mode
    VECTOR2D               m_lastValidPoint;

    /// Contains the list of items that are currently modified by the dragger
    ITEM_SET m_draggedItems;

    /// If true, moves the connection lines without maintaining 45 degrees corners
    bool               m_freeAngleMode;
    bool               m_forceMarkObstaclesMode;
    bool               m_isBreak;      ///< Breaking the segment on its center handle (DM_BREAK)
    LINE               m_unbrokenLine; ///< The broken segment's line as it was, for a drag back onto it
    MOUSE_TRAIL_TRACER m_mouseTrailTracer;

    /// The drag as it was before the step under way, to take the step back
    struct STEP
    {
        NODE*              m_lastNode;
        ITEM_SET           m_draggedItems;
        LINE               m_lastDragSolution;
        VIA_HANDLE         m_draggedVia;
        VECTOR2D           m_lastValidPoint;
        MOUSE_TRAIL_TRACER m_mouseTrailTracer;
        bool               m_dragStatus;
        bool               m_forceMarkObstaclesMode;
    };

    std::optional<STEP> m_step; ///< The step under way, if any
};

} // namespace PNS

#endif

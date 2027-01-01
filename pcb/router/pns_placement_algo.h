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

#ifndef __PNS_PLACEMENT_ALGO_H
#define __PNS_PLACEMENT_ALGO_H

#include <math/vector2d.h>
#include <wx/string.h>

#include "pns_algo_base.h"
#include "pns_sizes_settings.h"
#include "pns_itemset.h"

namespace PNS
{

class ROUTER;
class ITEM;
class NODE;

/**
 * Abstract class for a P&S placement/dragging algorithm.
 *
 * All subtools (drag, single/diff pair routing and meandering) are derived from it.
 */

class PLACEMENT_ALGO : public ALGO_BASE
{
public:
    PLACEMENT_ALGO( ROUTER* aRouter ) :
            ALGO_BASE( aRouter ) {};

    virtual ~PLACEMENT_ALGO() {};

    /**
     * Start placement/drag operation at point aP, taking item aStartItem as anchor
     * (unless NULL).
     */
    virtual bool Start( const VECTOR2I& aP, ITEM* aStartItem ) = 0;

    /**
     * Move the end of the currently routed primtive(s) to the point aP, taking
     * aEndItem as the anchor (if not NULL).
     * (unless NULL).
     */
    virtual bool Move( const VECTOR2I& aP, ITEM* aEndItem ) = 0;

    /**
     * Commit the currently routed items to the parent node, taking
     * aP as the final end point and aEndItem as the final anchor (if provided).
     * @return true, if route has been committed. May return false if the routing
     * result is violating design rules - in such case, the track is only committed
     * if ROUTING_SETTINGS::AllowDRCViolations() is on.
     */
    virtual bool FixRoute( const VECTOR2I& aP, ITEM* aEndItem, bool aForceFinish = false ) = 0;

    virtual std::optional<VECTOR2I> UnfixRoute() { return std::nullopt; };

    virtual bool CommitPlacement() { return false; };

    virtual bool AbortPlacement() { return false; };

    /**
     * Drop what only the part of the route that is not fixed did to the node CommitPlacement() takes, such as a loop it
     * would have removed, so that a route left with the pointer in hand commits what was fixed and no more (#1137).
     */
    virtual void DropUnfixedPart() {}

    virtual bool HasPlacedAnything() const { return false; }

    /**
     * Enable/disable a via at the end of currently routed trace.
     */
    virtual bool ToggleVia( bool aEnabled [[maybe_unused]] ) { return false; }

    /**
     * Return true if the placer is placing a via (or more vias).
     */
    virtual bool IsPlacingVia() const { return false; }

    /**
     * Set the current routing layer.
     */
    virtual bool SetLayer( int aLayer [[maybe_unused]] ) { return false; }

    /**
     * Return all routed/tuned traces.
     */
    virtual const ITEM_SET Traces() = 0;

    /**
     * Return the current start of the line(s) being placed/tuned.
     */
    virtual const VECTOR2I& CurrentStart() const = 0;

    /**
     * Return the current end of the line(s) being placed/tuned. It may not be equal
     * to the cursor position due to collisions.
     */
    virtual const VECTOR2I& CurrentEnd() const = 0;

    /// Whether what the last Move() laid gets to @a aTarget: what a fix there would connect (#1084)
    virtual bool HasReached( const VECTOR2I& aTarget ) { return CurrentEnd() == aTarget; }

    /// Why a fix of what the last Move() laid is refused, as the routing line says it; empty where the placer has
    /// nothing to say (#1352)
    virtual wxString FixRefusal() const { return wxEmptyString; }

    /**
     * Returns the net(s) of currently routed track(s).
     */
    virtual const std::vector<NET_HANDLE> CurrentNets() const = 0;

    /**
     * Return the layer of currently routed track.
     */
    virtual int CurrentLayer() const = 0;

    /**
     * Return the most recent board state.
     */
    virtual NODE* CurrentNode( bool aLoopsRemoved = false ) const = 0;

    /**
     * Toggle the current posture (straight/diagonal) of the trace head.
     */
    virtual void FlipPosture() {}

    /**
     * Keep the posture as it is now, and put it back: for a search that flips the posture to try both (#518), where a
     * flip marks the posture as chosen by hand and a second flip does not undo that.
     */
    virtual void KeepPosture() {}
    virtual void RestorePosture() {}

    /**
     * Forget how the part of the route that is not fixed was laid, so that the next Move() lays it again from the last
     * fixed point as a route started there would be laid: a change of the router's mode then shows at once (#515).
     */
    virtual void ForgetUnfixedPart() {}

    /**
     * Perform on-the-fly update of the width, via diameter & drill size from
     * a settings class. Used to dynamically change these parameters as
     * the track is routed.
     */
    virtual void UpdateSizes( const SIZES_SETTINGS& aSizes [[maybe_unused]] ) {}

    /**
     * Force the router to place a straight 90/45 degree trace (with the end
     * as near to the cursor as possible) instead of a standard 135 degree
     * two-segment bend.
     */
    virtual void SetOrthoMode( bool aOrthoMode [[maybe_unused]] ) {}

    /**
     * Return the nets of all currently routed trace(s)
     */
    virtual void GetModifiedNets( std::vector<NET_HANDLE>& aNets [[maybe_unused]] ) const {}

protected:
    virtual bool removeLoops( NODE* aNode, LINE& aLatest );

    /**
     * Assemble a line starting from segment or arc aLatest, removes collinear segments
     * and redundant vertices.  If a simplification has been found, replaces the old line
     * with the simplified one in \a aNode.
     */
    virtual bool simplifyNewLine( NODE* aNode, LINKED_ITEM* aLatest );
};

} // namespace PNS

#endif

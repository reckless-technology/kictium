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

#include "pcb_select_scopes.h"

#include <algorithm>
#include <cmath>

#include <board.h>
#include <footprint.h>
#include <geometry/shape_line_chain.h>
#include <pad.h>
#include <pcb_generator.h>
#include <pcb_track.h>
#include <zone.h>


namespace
{
/// Every object that is not inside a footprint
template <typename FUNCTION>
void forEachTopLevelItem( const BOARD& aBoard, FUNCTION&& aVisit )
{
    for( BOARD_ITEM* item : aBoard.Tracks() )
        aVisit( item );

    for( BOARD_ITEM* item : aBoard.Zones() )
        aVisit( item );

    for( BOARD_ITEM* item : aBoard.Drawings() )
        aVisit( item );

    for( BOARD_ITEM* item : aBoard.Generators() )
        aVisit( item );
}


/// What a footprint holds that can be picked by itself: its pads, text and graphics
std::vector<BOARD_ITEM*> childrenOf( const FOOTPRINT& aFootprint )
{
    std::vector<BOARD_ITEM*> children;

    aFootprint.RunOnChildren(
            [&]( BOARD_ITEM* aChild )
            {
                children.push_back( aChild );
            },
            RECURSE_MODE::NO_RECURSE );

    return children;
}
} // namespace


namespace PCB_SELECT_SCOPES
{
std::vector<BOARD_ITEM*> ItemsOnLayer( const BOARD& aBoard, PCB_LAYER_ID aLayer )
{
    std::vector<BOARD_ITEM*> items;

    forEachTopLevelItem( aBoard,
                         [&]( BOARD_ITEM* aItem )
                         {
                             if( aItem->IsOnLayer( aLayer ) )
                                 items.push_back( aItem );
                         } );

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( footprint->GetLayer() == aLayer )
        {
            items.push_back( footprint );
            continue;
        }

        for( BOARD_ITEM* child : childrenOf( *footprint ) )
        {
            if( child->IsOnLayer( aLayer ) )
                items.push_back( child );
        }
    }

    return items;
}


std::vector<BOARD_ITEM*> FreeItems( const BOARD& aBoard )
{
    std::vector<BOARD_ITEM*> items;

    forEachTopLevelItem( aBoard,
                         [&]( BOARD_ITEM* aItem )
                         {
                             items.push_back( aItem );
                         } );

    return items;
}


std::vector<BOARD_ITEM*> LockedItems( const BOARD& aBoard )
{
    std::vector<BOARD_ITEM*> items;

    forEachTopLevelItem( aBoard,
                         [&]( BOARD_ITEM* aItem )
                         {
                             if( aItem->IsLocked() )
                                 items.push_back( aItem );
                         } );

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        if( footprint->IsLocked() )
        {
            items.push_back( footprint );
            continue;
        }

        for( BOARD_ITEM* child : childrenOf( *footprint ) )
        {
            if( child->IsLocked() )
                items.push_back( child );
        }
    }

    return items;
}


std::vector<PAD*> OffGridPads( const BOARD& aBoard, const VECTOR2D& aGrid, const VECTOR2D& aOrigin )
{
    auto isOnAxis = []( double aCoordinate, double aOrigin, double aSpacing )
    {
        if( aSpacing <= 0.0 )
            return true;

        double steps = ( aCoordinate - aOrigin ) / aSpacing;

        return std::abs( ( steps - std::round( steps ) ) * aSpacing ) <= 1.0 + 1e-3;
    };

    std::vector<PAD*> pads;

    for( FOOTPRINT* footprint : aBoard.Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            VECTOR2I center = pad->GetPosition();

            if( !isOnAxis( center.x, aOrigin.x, aGrid.x ) || !isOnAxis( center.y, aOrigin.y, aGrid.y ) )
                pads.push_back( pad );
        }
    }

    return pads;
}


std::vector<BOARD_ITEM*> ItemsOutsideArea( const BOARD& aBoard, const BOX2I& aArea )
{
    std::vector<BOARD_ITEM*> items;

    auto addIfOutside = [&]( BOARD_ITEM* aItem )
    {
        if( !aItem->HitTest( aArea, false ) )
            items.push_back( aItem );
    };

    forEachTopLevelItem( aBoard, addIfOutside );

    for( FOOTPRINT* footprint : aBoard.Footprints() )
        addIfOutside( footprint );

    return items;
}


SHAPE_LINE_CHAIN LineOutline( const VECTOR2I& aStart, const VECTOR2I& aEnd )
{
    // A line has no inside to test against, so it is a quadrilateral a unit to each side of it, which every
    // object that crosses or touches the line also crosses or touches
    VECTOR2D direction( aEnd - aStart );
    double   length = direction.EuclideanNorm();
    VECTOR2D normal = length > 0.0 ? VECTOR2D( -direction.y, direction.x ) / length : VECTOR2D( 0.0, 1.0 );
    VECTOR2I offset( KiROUND( normal.x ), KiROUND( normal.y ) );

    SHAPE_LINE_CHAIN outline;

    outline.Append( aStart + offset );
    outline.Append( aEnd + offset );
    outline.Append( aEnd - offset );
    outline.Append( aStart - offset );
    outline.SetClosed( true );

    return outline;
}
} // namespace PCB_SELECT_SCOPES

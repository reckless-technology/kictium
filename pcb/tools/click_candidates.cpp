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

#include <tools/click_candidates.h>

#include <algorithm>
#include <cstdint>

#include <board_item.h>
#include <footprint.h>


int CLICK_CANDIDATES::KindRank( const BOARD_ITEM& aItem )
{
    switch( aItem.Type() )
    {
    case PCB_PAD_T:
    case PCB_VIA_T: return 0;
    case PCB_TRACE_T:
    case PCB_ARC_T: return 1;
    case PCB_FOOTPRINT_T: return 2;
    case PCB_SHAPE_T:
    case PCB_TEXT_T:
    case PCB_TEXTBOX_T:
    case PCB_FIELD_T: return 3;
    case PCB_ZONE_T: return 5;
    default: return 4;
    }
}


std::vector<BOARD_ITEM*> CLICK_CANDIDATES::Order( const std::vector<BOARD_ITEM*>& aItems, PCB_LAYER_ID aActiveLayer,
                                                  const VECTOR2I& aWhere, int aAccuracy,
                                                  bool aAreFootprintChildrenLocked )
{
    // A part's primitives are locked to it: a click on its pad, outline, text or silk is a click on the part
    std::vector<BOARD_ITEM*> ordered;
    std::vector<BOARD_ITEM*> lockedChildHits; // footprints reached through a child lying on the active layer

    for( BOARD_ITEM* item : aItems )
    {
        FOOTPRINT* parent =
                aAreFootprintChildrenLocked && item->Type() != PCB_FOOTPRINT_T ? item->GetParentFootprint() : nullptr;

        BOARD_ITEM* chosen = parent ? static_cast<BOARD_ITEM*>( parent ) : item;

        if( parent && item->IsOnLayer( aActiveLayer ) )
            lockedChildHits.push_back( parent );

        if( std::find( ordered.begin(), ordered.end(), chosen ) == ordered.end() )
            ordered.push_back( chosen );
    }

    auto isOnActiveLayer = [&]( const BOARD_ITEM* aItem )
    {
        if( aItem->Type() == PCB_FOOTPRINT_T )
        {
            return std::find( lockedChildHits.begin(), lockedChildHits.end(), aItem ) != lockedChildHits.end()
                   || static_cast<const FOOTPRINT*>( aItem )->HitTestOnLayer( aWhere, aActiveLayer, aAccuracy );
        }

        return aItem->IsOnLayer( aActiveLayer );
    };

    std::vector<std::pair<int, BOARD_ITEM*>> keyed;

    for( BOARD_ITEM* item : ordered )
        keyed.emplace_back( ( isOnActiveLayer( item ) ? 0 : 100 ) + KindRank( *item ), item );

    std::stable_sort( keyed.begin(), keyed.end(),
                      []( const std::pair<int, BOARD_ITEM*>& aLeft, const std::pair<int, BOARD_ITEM*>& aRight )
                      {
                          return aLeft.first < aRight.first;
                      } );

    for( size_t i = 0; i < keyed.size(); ++i )
        ordered[i] = keyed[i].second;

    return ordered;
}


BOARD_ITEM* CLICK_CYCLE::Next( const VECTOR2I& aWhere, const std::vector<BOARD_ITEM*>& aOrdered, int aSlop )
{
    const int64_t dx = aWhere.x - m_lastPoint.x;
    const int64_t dy = aWhere.y - m_lastPoint.y;
    const bool    isSameSpot = m_index >= 0 && dx * dx + dy * dy <= int64_t( aSlop ) * aSlop;

    if( isSameSpot && aOrdered == m_lastOrdered )
        m_index = ( m_index + 1 ) % int( aOrdered.size() );
    else
        m_index = 0;

    m_lastPoint = aWhere;
    m_lastOrdered = aOrdered;

    return aOrdered[m_index];
}


void CLICK_CYCLE::Reset()
{
    m_index = -1;
    m_lastOrdered.clear();
}

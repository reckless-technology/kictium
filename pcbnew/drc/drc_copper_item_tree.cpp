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

#include <drc/drc_copper_item_tree.h>

#include <algorithm>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_barcode.h>
#include <pcb_dimension.h>
#include <pcb_field.h>
#include <pcb_table.h>
#include <pcb_tablecell.h>
#include <pcb_text.h>
#include <pcb_textbox.h>
#include <pcb_track.h>
#include <zone.h>


namespace
{

/// An edit that changes more than this share of the owners is followed by a full build instead
constexpr size_t LARGE_EDIT_DIVISOR = 4;

/// ... but an edit of this many owners or fewer is always followed
constexpr size_t SMALL_EDIT_OWNERS = 256;


/// The items of a drawing the copper tree holds, as DRC_TEST_PROVIDER::forEachGeometryItem() selects them
bool isCopperTreeDrawing( const BOARD_ITEM* aItem )
{
    KICAD_T type = aItem->Type();

    return type == PCB_SHAPE_T || type == PCB_TEXT_T || type == PCB_TEXTBOX_T || type == PCB_BARCODE_T
           || BaseType( type ) == PCB_DIMENSION_T || BaseType( type ) == PCB_TABLE_T;
}


/// True if @a aItem's shape can change without the item being edited
bool isVolatile( const BOARD_ITEM* aItem )
{
    if( BaseType( aItem->Type() ) == PCB_DIMENSION_T || aItem->Type() == PCB_BARCODE_T )
        return true;

    // Text that refers to text variables shows what other items, the project or the board say
    if( const EDA_TEXT* text = dynamic_cast<const EDA_TEXT*>( aItem ) )
        return text->HasTextVars();

    return false;
}


/// True if @a aItem is a pad or a via whose flashing on a layer follows what is connected to it there
bool hasConditionalFlashing( const BOARD_ITEM* aItem )
{
    if( aItem->Type() == PCB_PAD_T )
        return static_cast<const PAD*>( aItem )->Padstack().UnconnectedLayerMode() != UNCONNECTED_LAYER_MODE::KEEP_ALL;

    if( aItem->Type() == PCB_VIA_T )
    {
        return static_cast<const PCB_VIA*>( aItem )->Padstack().UnconnectedLayerMode()
               != UNCONNECTED_LAYER_MODE::KEEP_ALL;
    }

    return false;
}


void mergeLargest( std::optional<int>& aLargest, int aValue )
{
    aLargest = aLargest ? std::max( *aLargest, aValue ) : aValue;
}

} // namespace


DRC_COPPER_ITEM_TREE::DRC_COPPER_ITEM_TREE( int aLargestClearance, const LSET& aCopperLayers ) :
        m_largestClearance( aLargestClearance ),
        m_copperLayers( aCopperLayers )
{
}


DRC_COPPER_ITEM_TREE::~DRC_COPPER_ITEM_TREE() = default;


const BOARD_ITEM* DRC_COPPER_ITEM_TREE::OwnerOf( const BOARD_ITEM* aItem )
{
    if( FOOTPRINT* footprint = aItem->GetParentFootprint() )
        return footprint;

    if( aItem->Type() == PCB_TABLECELL_T && aItem->GetParent() )
        return OwnerOf( static_cast<const BOARD_ITEM*>( aItem->GetParent() ) );

    return aItem;
}


void DRC_COPPER_ITEM_TREE::forEachOwner( BOARD* aBoard, const std::function<void( BOARD_ITEM* )>& aVisit )
{
    for( PCB_TRACK* track : aBoard->Tracks() )
        aVisit( track );

    for( BOARD_ITEM* drawing : aBoard->Drawings() )
        aVisit( drawing );

    for( ZONE* zone : aBoard->Zones() )
        aVisit( zone );

    for( FOOTPRINT* footprint : aBoard->Footprints() )
        aVisit( footprint );
}


void DRC_COPPER_ITEM_TREE::indexItem( BOARD_ITEM* aItem, OWNER_RECORD& aRecord )
{
    LSET copperLayers = aItem->GetLayerSet() & m_copperLayers;

    // A pad's hole pierces every copper layer
    if( aItem->Type() == PCB_PAD_T && static_cast<PAD*>( aItem )->HasHole() )
        copperLayers = m_copperLayers;

    if( copperLayers.none() )
        return;

    if( aItem->Type() == PCB_FIELD_T && !static_cast<PCB_FIELD*>( aItem )->IsVisible() )
        return;

    aRecord.isVolatile = aRecord.isVolatile || isVolatile( aItem );

    bool isConditionallyFlashed = hasConditionalFlashing( aItem );

    copperLayers.RunOnLayers(
            [&]( PCB_LAYER_ID aLayer )
            {
                std::shared_ptr<SHAPE> shape =
                        aItem->GetEffectiveShape( aLayer, FLASHING::DEFAULT, CLEARANCE_CONSTRAINT );

                wxCHECK2_MSG( shape, return, wxT( "Item does not have a valid shape for this layer" ) );

                makeEntries( aItem, aItem, shape, m_largestClearance,
                             [&]( const int aMin[2], const int aMax[2], ITEM_WITH_SHAPE* aShape )
                             {
                                 ENTRY entry{ aLayer,
                                              { aMin[0], aMin[1] },
                                              { aMax[0], aMax[1] },
                                              std::unique_ptr<ITEM_WITH_SHAPE>( aShape ) };
                                 BOX2I box =
                                         BOX2I::ByCorners( VECTOR2I( aMin[0], aMin[1] ), VECTOR2I( aMax[0], aMax[1] ) );

                                 aRecord.extent.Merge( box );

                                 if( isConditionallyFlashed )
                                     aRecord.conditionalFlashExtent.Merge( box );

                                 aRecord.entries.push_back( std::move( entry ) );
                             } );
            } );
}


void DRC_COPPER_ITEM_TREE::indexOwner( BOARD_ITEM* aOwner, OWNER_RECORD& aRecord )
{
    aRecord.entries.clear();
    aRecord.extent = BOX2I();
    aRecord.conditionalFlashExtent = BOX2I();
    aRecord.isVolatile = false;
    aRecord.largestClearance.reset();
    aRecord.hasBarcode = false;
    aRecord.indexed = m_visit;

    // The items and the order are DRC_TEST_PROVIDER::forEachGeometryItem()'s for the copper item types
    auto indexDrawing = [&]( BOARD_ITEM* aDrawing )
    {
        if( aDrawing->Type() == PCB_BARCODE_T && aDrawing->GetLayerSet().any() )
            aRecord.hasBarcode = true;

        if( !( aDrawing->GetLayerSet() & m_copperLayers ).any() || !isCopperTreeDrawing( aDrawing ) )
            return;

        indexItem( aDrawing, aRecord );

        if( BaseType( aDrawing->Type() ) == PCB_TABLE_T )
        {
            for( PCB_TABLECELL* cell : static_cast<PCB_TABLE*>( aDrawing )->GetCells() )
                indexItem( cell, aRecord );
        }
    };

    switch( aOwner->Type() )
    {
    case PCB_TRACE_T:
    case PCB_ARC_T:
    case PCB_VIA_T: indexItem( aOwner, aRecord ); break;

    case PCB_ZONE_T:
        // No entries: a zone's fill has its own tree.  Its clearance reaches the board's largest, and its outline
        // is where an edit of it can change the flashing of a pad or via (a teardrop is a zone).
        mergeLargest( aRecord.largestClearance, static_cast<ZONE*>( aOwner )->GetLocalClearance().value() );
        // The outline's own box: ZONE::GetBoundingBox() takes the board's cache lock, which an update holds
        aRecord.extent = static_cast<ZONE*>( aOwner )->Outline()->BBox();
        break;

    case PCB_FOOTPRINT_T:
    {
        FOOTPRINT* footprint = static_cast<FOOTPRINT*>( aOwner );

        for( PCB_FIELD* field : footprint->GetFields() )
        {
            if( ( field->GetLayerSet() & m_copperLayers ).any() )
                indexItem( field, aRecord );
        }

        for( PAD* pad : footprint->Pads() )
        {
            if( pad->HasHole() || ( pad->GetLayerSet() & m_copperLayers ).any() )
                indexItem( pad, aRecord );

            if( std::optional<int> override = pad->GetClearanceOverrides( nullptr ) )
                mergeLargest( aRecord.largestClearance, *override );
        }

        for( BOARD_ITEM* drawing : footprint->GraphicalItems() )
            indexDrawing( drawing );

        for( ZONE* zone : footprint->Zones() )
            mergeLargest( aRecord.largestClearance, zone->GetLocalClearance().value() );

        break;
    }

    default: indexDrawing( aOwner ); break;
    }
}


void DRC_COPPER_ITEM_TREE::packLayers( const LSET& aLayers, const std::vector<OWNER_RECORD*>& aOrdered )
{
    std::map<int, drc_rtree_builder> builders;

    for( const OWNER_RECORD* record : aOrdered )
    {
        for( const ENTRY& entry : record->entries )
        {
            if( aLayers.test( entry.layer ) )
                builders[entry.layer].Add( entry.min, entry.max, entry.shape.get() );
        }
    }

    for( PCB_LAYER_ID layer : aLayers )
    {
        auto it = builders.find( layer );

        // A layer with nothing on it has no tree, as in a full build
        if( it == builders.end() )
        {
            m_tree.erase( layer );
            m_minPadding.erase( layer );
            continue;
        }

        m_tree[layer] = it->second.Build();
        m_minPadding[layer] = m_largestClearance;
    }

    m_count = 0;

    for( const auto& [owner, record] : m_owners )
        m_count += record.entries.size();
}


void DRC_COPPER_ITEM_TREE::summarize()
{
    m_largestItemClearance.reset();
    m_hasBarcodes = false;

    for( const auto& [owner, record] : m_owners )
    {
        if( record.largestClearance )
            mergeLargest( m_largestItemClearance, *record.largestClearance );

        m_hasBarcodes = m_hasBarcodes || record.hasBarcode;
    }
}


bool DRC_COPPER_ITEM_TREE::BuildFrom( BOARD* aBoard, const std::function<bool()>& aIsCancelled,
                                      std::atomic<size_t>* aDone )
{
    std::vector<OWNER_RECORD*> ordered;
    bool                       isCancelled = false;

    m_owners.clear();
    m_tree.clear();
    m_minPadding.clear();
    m_count = 0;
    ++m_visit;

    forEachOwner( aBoard,
                  [&]( BOARD_ITEM* aOwner )
                  {
                      if( isCancelled || ( aIsCancelled && aIsCancelled() ) )
                      {
                          isCancelled = true;
                          return;
                      }

                      OWNER_RECORD& record = m_owners[aOwner];
                      record.visit = m_visit;
                      indexOwner( aOwner, record );
                      ordered.push_back( &record );

                      if( aDone )
                          aDone->fetch_add( 1 );
                  } );

    if( isCancelled )
        return false;

    packLayers( m_copperLayers, ordered );
    summarize();
    return true;
}


bool DRC_COPPER_ITEM_TREE::Update( BOARD* aBoard, const std::unordered_set<const BOARD_ITEM*>& aEditedOwners )
{
    m_lastUpdateReindexCount = 0;

    if( aEditedOwners.size() > std::max( SMALL_EDIT_OWNERS, m_owners.size() / LARGE_EDIT_DIVISOR ) )
        return false;

    ++m_visit;

    std::vector<OWNER_RECORD*>                         ordered;
    std::vector<std::pair<BOARD_ITEM*, OWNER_RECORD*>> unchanged;
    LSET                                               dirtyLayers;
    std::vector<BOX2I>                                 dirtyAreas;

    // What a reindexed or dropped record held stays alive until the layers are packed again, since the trees of
    // those layers still point at it
    std::vector<std::vector<ENTRY>> retired;

    auto retire = [&]( OWNER_RECORD& aRecord )
    {
        for( const ENTRY& entry : aRecord.entries )
            dirtyLayers.set( entry.layer );

        if( aRecord.extent.IsValid() )
            dirtyAreas.push_back( aRecord.extent );

        retired.push_back( std::move( aRecord.entries ) );
        aRecord.entries.clear();
    };

    auto reindex = [&]( BOARD_ITEM* aOwner, OWNER_RECORD& aRecord )
    {
        retire( aRecord );
        indexOwner( aOwner, aRecord );

        for( const ENTRY& entry : aRecord.entries )
            dirtyLayers.set( entry.layer );

        if( aRecord.extent.IsValid() )
            dirtyAreas.push_back( aRecord.extent );

        ++m_lastUpdateReindexCount;
    };

    // Only here, walking the board, is an owner known to be alive
    forEachOwner( aBoard,
                  [&]( BOARD_ITEM* aOwner )
                  {
                      auto [it, isNew] = m_owners.try_emplace( aOwner );
                      OWNER_RECORD& record = it->second;

                      record.visit = m_visit;

                      if( isNew || record.isVolatile || aEditedOwners.contains( aOwner ) )
                          reindex( aOwner, record );
                      else if( record.conditionalFlashExtent.IsValid() )
                          unchanged.emplace_back( aOwner, &record );

                      ordered.push_back( &record );
                  } );

    // An owner the walk did not reach has left the board, and may be gone: drop its entries by key
    for( auto it = m_owners.begin(); it != m_owners.end(); )
    {
        if( it->second.visit != m_visit )
        {
            retire( it->second );
            it = m_owners.erase( it );
        }
        else
        {
            ++it;
        }
    }

    // A pad or via that removes unconnected layers flashes where something touches it, so an edit near one can
    // change its shape.  The walk reached each of these, so each is alive.
    if( !dirtyAreas.empty() )
    {
        std::vector<BOX2I> editedAreas = dirtyAreas;

        for( auto& [owner, record] : unchanged )
        {
            if( record->indexed == m_visit )
                continue;

            for( const BOX2I& area : editedAreas )
            {
                if( area.Intersects( record->conditionalFlashExtent ) )
                {
                    reindex( owner, *record );
                    break;
                }
            }
        }
    }

    if( dirtyLayers.any() )
        packLayers( dirtyLayers & m_copperLayers, ordered );

    summarize();
    return true;
}

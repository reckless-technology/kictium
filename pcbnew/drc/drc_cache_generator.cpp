/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers.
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

#include <common.h>
#include <board_design_settings.h>
#include <pad.h>
#include <pcb_board_outline.h>
#include <footprint.h>
#include <thread_pool.h>
#include <zone.h>
#include <connectivity/connectivity_data.h>
#include <drc/drc_engine.h>
#include <drc/drc_rtree.h>
#include <drc/drc_cache_generator.h>
#include <drc/drc_copper_item_tree.h>
#include <core/profile.h>

#include <algorithm>
#include <mutex>
#include <set>

static const wxChar* traceDrcProfile = wxT( "KICAD_DRC_PROFILE" );


bool DRC_CACHE_GENERATOR::Run()
{
    m_board = m_drcEngine->GetBoard();

    // Everything below appends to the board's DRC caches rather than replacing them, so they
    // have to start out empty.  A batch run builds the trees again too, even inside an edit.
    m_board->IncrementTimeStamp();
    m_board->InvalidateDrcTrees();

    computeLargestClearances();

    std::vector<ZONE*> allZones = collectZones();

    if( !RebuildCopperItemTree() )
        return false; // DRC cancelled

    if( !reportPhase( _( "Tessellating copper zones..." ) ) )
        return false; // DRC cancelled

    // Cache zone bounding boxes, triangulation, copper zone rtrees, and footprint courtyards
    // before we start.

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        footprint->BuildCourtyardCaches();
        footprint->BuildNetTieCache();
    }

    if( !cacheZones( allZones ) )
        return false; // DRC cancelled

    m_board->m_ZoneIsolatedIslandsMap.clear();

    for( ZONE* zone : m_board->Zones() )
    {
        if( !zone->GetIsRuleArea() && !zone->IsTeardropArea() && !zone->IsCopperThieving() )
        {
            zone->GetLayerSet().RunOnLayers(
                    [&]( PCB_LAYER_ID layer )
                    {
                        m_board->m_ZoneIsolatedIslandsMap[zone][layer] = ISOLATED_ISLANDS();
                    } );
        }
    }

    m_board->UpdateBoardOutline();

    if( m_board->BoardOutline() )
        m_board->BoardOutline()->GetOutline().BuildBBoxCaches();

    std::shared_ptr<CONNECTIVITY_DATA> connectivity = m_board->GetConnectivity();

    connectivity->ClearRatsnest();
    connectivity->Build( m_board, m_drcEngine->GetProgressReporter() );
    connectivity->FillIsolatedIslandsMap( m_board->m_ZoneIsolatedIslandsMap, true );

    return !m_drcEngine->IsCancelled();
}


bool DRC_CACHE_GENERATOR::RunScoped( const DRC_ITEM_SCOPE* aScope )
{
    PROF_TIMER stepTimer;

    auto traceStep = [&]( const wxChar* aStep )
    {
        wxLogTrace( traceDrcProfile, "Scoped DRC cache step '%s' took %0.3f ms", aStep, stepTimer.msecs() );
        stepTimer.Start();
    };

    m_board = m_drcEngine->GetBoard();

    // The lists below are appended to, and the clearances grown, so the board's run-time caches start out empty, as
    // in a batch run.  The DRC trees are kept: every commit brought them up to date or dropped them.
    {
        BOARD::DRC_TREES_EDIT keepTrees( m_board );
        m_board->IncrementTimeStamp();
    }

    std::shared_ptr<DRC_COPPER_ITEM_TREE> keptTree = m_board->m_CopperItemRTreeCache;

    // The run can be called off between any two steps, as well as in the loops that report progress
    if( !m_drcEngine->PulseProgress( true ) )
        return false;

    computeLargestClearances( keptTree.get() );
    traceStep( wxT( "largest clearances" ) );

    if( !m_drcEngine->PulseProgress( true ) )
        return false;

    std::vector<ZONE*> allZones = collectZones();
    traceStep( wxT( "zone lists" ) );

    if( !m_drcEngine->PulseProgress( true ) )
        return false;

    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );
    bool isTreeUsable = keptTree && keptTree->GetLargestClearance() == m_board->m_DRCMaxClearance
                        && keptTree->GetCopperLayers() == boardCopperLayers;

    keptTree.reset();

    if( !isTreeUsable && !RebuildCopperItemTree() )
        return false; // DRC cancelled

    traceStep( isTreeUsable ? wxT( "copper item tree (kept)" ) : wxT( "copper item tree" ) );

    if( !m_drcEngine->PulseProgress( true ) )
        return false;

    // A courtyard follows its footprint's moves and is built when first asked for, so only the
    // scope's footprints need theirs again.  A net tie's cache is read for every item near it.
    std::set<FOOTPRINT*> scopeFootprints;

    if( aScope )
    {
        for( BOARD_ITEM* item : aScope->GetItems() )
        {
            if( item->Type() == PCB_FOOTPRINT_T )
                scopeFootprints.insert( static_cast<FOOTPRINT*>( item ) );
            else if( FOOTPRINT* parent = item->GetParentFootprint() )
                scopeFootprints.insert( parent );
        }
    }

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        if( !m_drcEngine->PulseProgress() )
            return false;

        if( !aScope || scopeFootprints.contains( footprint ) )
        {
            footprint->BuildCourtyardCaches();
            footprint->BuildNetTieCache();
        }
        else if( footprint->IsNetTie() )
        {
            footprint->BuildNetTieCache();
        }
    }

    traceStep( wxT( "footprint caches" ) );

    // Every rule area, for the conditions that read them.  Of the copper zones, a scope that holds
    // a zone needs all of them, since any item near the zone is then tested against every zone near
    // it; otherwise only those an item of the scope reaches, as the providers' zone queries do.
    // A zone whose fill tree a commit kept needs only its bounding box cached again.
    std::vector<ZONE*> zones;
    std::vector<ZONE*> reachedZones;

    if( !aScope || aScope->HasZones() )
    {
        reachedZones = allZones;
    }
    else
    {
        std::vector<BOX2I> reach;

        for( BOARD_ITEM* item : aScope->GetItems() )
        {
            BOX2I box = item->GetBoundingBox();
            box.Inflate( m_board->m_DRCMaxClearance );
            reach.push_back( box );
        }

        for( ZONE* zone : allZones )
        {
            if( zone->GetIsRuleArea() )
            {
                reachedZones.push_back( zone );
                continue;
            }

            BOX2I zoneBox = zone->GetBoundingBox();

            if( std::any_of( reach.begin(), reach.end(),
                             [&]( const BOX2I& aBox )
                             {
                                 return aBox.Intersects( zoneBox );
                             } ) )
            {
                reachedZones.push_back( zone );
            }
        }
    }

    for( ZONE* zone : reachedZones )
    {
        if( !m_drcEngine->PulseProgress() )
            return false;

        if( !zone->GetIsRuleArea() && zone->IsOnCopperLayer() && m_board->GetCopperZoneRTree( zone ) )
            zone->CacheBoundingBox();
        else
            zones.push_back( zone );
    }

    bool finished = cacheZones( zones );
    traceStep( wxT( "zone caches" ) );
    return finished && m_drcEngine->PulseProgress( true );
}


void DRC_CACHE_GENERATOR::computeLargestClearances( const DRC_COPPER_ITEM_TREE* aKeptTree )
{
    int&           largestClearance = m_board->m_DRCMaxClearance;
    int&           largestPhysicalClearance = m_board->m_DRCMaxPhysicalClearance;
    DRC_CONSTRAINT worstConstraint;

    if( aKeptTree )
    {
        // BOARD::GetMaxClearanceValue(), with the pads and zones read from the tree, which a commit kept current
        int boardClearance = m_board->GetDesignSettings().GetBiggestClearanceValue();

        if( std::optional<int> itemClearance = aKeptTree->GetLargestItemClearance() )
            boardClearance = std::max( boardClearance, *itemClearance );

        largestClearance = std::max( largestClearance, boardClearance );
    }
    else
    {
        largestClearance = std::max( largestClearance, m_board->GetMaxClearanceValue() );
    }

    // Only consider unconditional constraints for the global maximum.  Conditional constraints
    // (like the barcode physical clearance default) apply only to specific item types and
    // should not inflate the R-tree query radius for all items on the board.
    if( m_drcEngine->QueryWorstConstraint( PHYSICAL_CLEARANCE_CONSTRAINT, worstConstraint, true ) )
        largestPhysicalClearance = worstConstraint.GetValue().Min();

    if( m_drcEngine->QueryWorstConstraint( PHYSICAL_HOLE_CLEARANCE_CONSTRAINT, worstConstraint, true ) )
        largestPhysicalClearance = std::max( largestPhysicalClearance, worstConstraint.GetValue().Min() );

    // If the unconditional max is 0, check for conditional constraints that may still apply.
    // User-defined conditional rules always need the test to run.  The implicit barcode rule
    // only needs the test if barcodes actually exist on the board.
    if( largestPhysicalClearance <= 0 )
    {
        int conditionalMax = 0;

        if( m_drcEngine->QueryWorstConstraint( PHYSICAL_CLEARANCE_CONSTRAINT, worstConstraint ) )
            conditionalMax = worstConstraint.GetValue().Min();

        if( m_drcEngine->QueryWorstConstraint( PHYSICAL_HOLE_CLEARANCE_CONSTRAINT, worstConstraint ) )
            conditionalMax = std::max( conditionalMax, worstConstraint.GetValue().Min() );

        if( conditionalMax > 0 )
        {
            if( m_drcEngine->HasUserDefinedPhysicalConstraint() )
            {
                largestPhysicalClearance = conditionalMax;
            }
            else
            {
                bool hasMatchingItems = false;

                if( aKeptTree )
                {
                    hasMatchingItems = aKeptTree->HasBarcodes();
                }
                else
                {
                    forEachGeometryItem( { PCB_BARCODE_T }, LSET::AllLayersMask(),
                                         [&]( BOARD_ITEM* item [[maybe_unused]] ) -> bool
                                         {
                                             hasMatchingItems = true;
                                             return false;
                                         } );
                }

                if( hasMatchingItems )
                    largestPhysicalClearance = conditionalMax;
            }
        }
    }

    // Ensure algorithmic safety
    largestClearance = std::min( largestClearance, INT_MAX / 3 );
    largestPhysicalClearance = std::min( largestPhysicalClearance, INT_MAX / 3 );
}


std::vector<ZONE*> DRC_CACHE_GENERATOR::collectZones()
{
    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );

    std::vector<ZONE*> allZones;

    auto cacheBBoxes =
            []( ZONE* zone, const LSET& copperLayers )
            {
                if( !zone->GetParentFootprint() )
                    zone->Outline()->BuildBBoxCaches();

                for( PCB_LAYER_ID layer : copperLayers )
                {
                    if( SHAPE_POLY_SET* fill = zone->GetFill( layer ) )
                        fill->BuildBBoxCaches();
                }
            };

    for( ZONE* zone : m_board->Zones() )
    {
        allZones.push_back( zone );

        if( !zone->GetIsRuleArea() )
        {
            m_board->m_DRCZones.push_back( zone );

            LSET zoneCopperLayers = zone->GetLayerSet() & boardCopperLayers;

            if( zoneCopperLayers.any() )
            {
                cacheBBoxes( zone, zoneCopperLayers );
                m_board->m_DRCCopperZones.push_back( zone );
            }
        }
    }

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        for( ZONE* zone : footprint->Zones() )
        {
            allZones.push_back( zone );

            if( !zone->GetIsRuleArea() )
            {
                m_board->m_DRCZones.push_back( zone );

                LSET zoneCopperLayers = zone->GetLayerSet() & boardCopperLayers;

                if( zoneCopperLayers.any() )
                {
                    cacheBBoxes( zone, zoneCopperLayers );
                    m_board->m_DRCCopperZones.push_back( zone );
                }
            }
        }
    }

    for( ZONE* zone : m_board->m_DRCCopperZones )
    {
        LSET zoneCopperLayers = zone->GetLayerSet() & boardCopperLayers;

        for( PCB_LAYER_ID layer : zoneCopperLayers )
            m_board->m_DRCCopperZonesByLayer[layer].push_back( zone );
    }

    return allZones;
}


bool DRC_CACHE_GENERATOR::cacheZones( const std::vector<ZONE*>& aZones )
{
    thread_pool&        tp = m_drcEngine->GetThreadPool();
    std::atomic<size_t> done( 1 );
    std::future_status  status;

    std::vector<std::future<size_t>> returns;

    returns.reserve( aZones.size() );

    auto cache_zones = [this, &done]( ZONE* aZone ) -> size_t
    {
        if( m_drcEngine->IsCancelled() )
            return 0;

        aZone->CacheBoundingBox();
        aZone->CacheTriangulation();

        if( !aZone->GetIsRuleArea() && aZone->IsOnCopperLayer() )
        {
            std::unique_ptr<DRC_RTREE> rtree = std::make_unique<DRC_RTREE>();

            // The tree indexes the triangles of a copy of the fill.  It is kept across commits, and moving or rotating
            // the zone changes its own fill in place, triangulating it again, before the commit that drops the tree.
            aZone->GetLayerSet().RunOnLayers(
                    [&]( PCB_LAYER_ID layer )
                    {
                        if( !IsCopperLayer( layer ) )
                            return;

                        std::shared_ptr<SHAPE> fill =
                                aZone->GetEffectiveShape( layer, FLASHING::DEFAULT, CLEARANCE_CONSTRAINT );

                        if( SHAPE_POLY_SET* poly = dynamic_cast<SHAPE_POLY_SET*>( fill.get() ) )
                            fill = std::make_shared<SHAPE_POLY_SET>( *poly );

                        rtree->InsertShape( aZone, fill, layer );
                    } );

            rtree->Build();

            {
                std::unique_lock<std::shared_mutex> writeLock( m_board->m_CachesMutex );
                m_board->m_CopperZoneRTreeCache[aZone] = std::move( rtree );
            }

            done.fetch_add( 1 );
        }

        return 1;
    };

    for( ZONE* zone : aZones )
    {
        returns.emplace_back( tp.submit_task(
                [cache_zones, zone]
                {
                    return cache_zones( zone );
                },
                m_drcEngine->GetPoolPriority() ) );
    }

    done.store( 1 );

    for( const std::future<size_t>& ret : returns )
    {
        status = ret.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) );

        while( status != std::future_status::ready )
        {
            reportProgress( done, aZones.size() );
            status = ret.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) );
        }
    }

    return !m_drcEngine->IsCancelled();
}

bool DRC_CACHE_GENERATOR::RebuildCopperItemTree()
{
    m_board = m_drcEngine->GetBoard();

    int          largestClearance = m_board->m_DRCMaxClearance;
    LSET         boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );
    thread_pool& tp = m_drcEngine->GetThreadPool();

    // One owner of the tree's at a time: tracks, drawings, zones and footprints
    size_t              count = m_board->Tracks().size() + m_board->Drawings().size() + m_board->Zones().size()
                                + m_board->Footprints().size();
    std::atomic<size_t> done( 1 );

    if( !reportPhase( _( "Gathering copper items..." ) ) )
        return false;   // DRC cancelled

    auto tree = std::make_shared<DRC_COPPER_ITEM_TREE>( largestClearance, boardCopperLayers );

    std::future<bool> retn = tp.submit_task(
            [&]() -> bool
            {
                return tree->BuildFrom(
                        m_board,
                        [&]()
                        {
                            return m_drcEngine->IsCancelled();
                        },
                        &done );
            },
            m_drcEngine->GetPoolPriority() );

    std::future_status status = retn.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) );

    while( status != std::future_status::ready )
    {
        reportProgress( done, count );
        status = retn.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) );
    }

    bool isBuilt = retn.get();

    {
        std::unique_lock<std::shared_mutex> writeLock( m_board->m_CachesMutex );
        m_board->m_CopperItemRTreeCache = isBuilt ? tree : nullptr;
    }

    return isBuilt && !m_drcEngine->IsCancelled();
}

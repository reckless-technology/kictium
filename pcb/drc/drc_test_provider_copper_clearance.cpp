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

#include <tuple>
#include <common.h>
#include <core/profile.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <layer_range.h>
#include <pcb_shape.h>
#include <pad.h>
#include <pcb_track.h>
#include <thread_pool.h>
#include <zone.h>

#include <geometry/seg.h>
#include <geometry/shape_poly_set.h>
#include <geometry/shape_segment.h>
#include <geometry/rtree/packed_rtree.h>

#include <drc/drc_engine.h>
#include <drc/drc_copper_item_tree.h>
#include <drc/drc_rtree.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_test_provider.h>
#include <drc/drc_creepage_utils.h>
#include <drc/drc_zone_index.h>
#include <pcb_dimension.h>

#include <future>
#include <map>
#include <optional>
#include <set>

static const wxChar* traceDrcProfile = wxT( "KICAD_DRC_PROFILE" );


/*
    Copper clearance test. Checks all copper items (pads, vias, tracks, drawings, zones) for their
    electrical clearance.

    Errors generated:
    - DRCE_CLEARANCE
    - DRCE_HOLE_CLEARANCE
    - DRCE_TRACKS_CROSSING
    - DRCE_SHORTING_ITEMS
*/

/**
 * What the reports of one pad or via against the others can differ by, apart from their layer: the other item,
 * the item whose hole is concerned, the error code, the required and actual distances and the severity
 */
using REPORTED_PAIRS = std::set<std::tuple<const BOARD_ITEM*, const BOARD_ITEM*, int, int, int, SEVERITY>>;


/// False for a report already made for another layer.  Without a record every report is a first one.
static bool isFirstReport( REPORTED_PAIRS* aReported, const BOARD_ITEM* aOther, const BOARD_ITEM* aHoleOwner,
                           int aErrorCode, int aRequired, int aActual, SEVERITY aSeverity )
{
    return !aReported || aReported->emplace( aOther, aHoleOwner, aErrorCode, aRequired, aActual, aSeverity ).second;
}


class DRC_TEST_PROVIDER_COPPER_CLEARANCE : public DRC_TEST_PROVIDER
{
public:
    DRC_TEST_PROVIDER_COPPER_CLEARANCE() :
            DRC_TEST_PROVIDER(),
            m_drcEpsilon( 0 )
    {
    }

    virtual ~DRC_TEST_PROVIDER_COPPER_CLEARANCE() = default;

    virtual bool Run() override;

    virtual bool SupportsItemScope() const override { return true; }

    virtual const wxString GetName() const override { return wxT( "clearance" ); };

private:
    /**
     * Checks for track/via/hole <-> clearance
     *
     * @param item Track to text
     * @param itemShape Primitive track shape
     * @param layer Which layer to test (in case of vias this can be multiple
     * @param other item against which to test the track item
     * @param aPreparedOther
     * @return false if there is a clearance violation reported, true if there is none
     */
    bool testSingleLayerItemAgainstItem( BOARD_ITEM* item, SHAPE* itemShape, PCB_LAYER_ID layer, BOARD_ITEM* other,
                                         SHAPE* aPreparedOther, REPORTED_PAIRS* aReported = nullptr );

    void testTrackClearances();

    /**
     * The net each free pad takes: that of the track, arc or via with the lowest UUID among those of another
     * net which touch it.  The whole board is asked, so that neither the order of the tests nor their scope
     * changes the answer.
     */
    std::map<const BOARD_ITEM*, int> findFreePadNets() const;

    bool testPadAgainstItem( PAD* pad, const std::shared_ptr<SHAPE>& padShape, PCB_LAYER_ID layer, BOARD_ITEM* other,
                             SHAPE* aPreparedOther, REPORTED_PAIRS* aReported = nullptr );

    void testPadClearances();

    /// Copper zones on aLayer reachable from aItem at the worst clearance; aZones is reused
    void collectZonesNear( BOARD_ITEM* aItem, PCB_LAYER_ID aLayer, std::vector<ZONE*>& aZones );

    void testGraphicClearances();

    void testZonesToZones();

    void testTeardropClearances();

    void testItemAgainstZone( BOARD_ITEM* aItem, ZONE* aZone, PCB_LAYER_ID aLayer );

    void testKnockoutTextAgainstZone( BOARD_ITEM* aText, NETINFO_ITEM** aInheritedNet, ZONE* aZone );

    /**
     * Find the NPTH holes without a net that are drilled wholly through copper of a pad of their
     * own footprint, and the net of that copper on each layer, into m_coveredHoleNets.  Which pads
     * cover which hole is kept on the board with its copper item tree (BOARD::m_DRCCoveredHoles), so
     * that a run works out only the footprints an edit changed.
     *
     * @return false if the run was cancelled.
     */
    bool collectCoveredHoles();

    /**
     * The net \a aItem is tested as on \a aLayer: its own, except that an NPTH hole without a net
     * drilled wholly through a pad of its own footprint takes that pad's net on that pad's layers.
     * Items of the same net are not tested against each other's holes, and the hole is inside
     * that pad's copper, so it is the pad, not the hole, that other copper must clear.
     */
    int effectiveNetCode( const BOARD_ITEM* aItem, PCB_LAYER_ID aLayer ) const;

    int sub_e( int aClearance ) { return std::max( 0, aClearance - m_drcEpsilon ); };

    /**
     * In a scoped run, index the boxes that an item's own bounding box has to touch for one of its
     * tests to find an item of the scope.  An item's copper query covers its bounding box grown by
     * at most the largest clearance, and finds a tree entry whose box, the entry's shape grown by
     * the largest clearance, it touches; its zone query covers the same box and finds a zone whose
     * bounding box it touches.  So each scope item's box is its bounding box joined with its shape
     * on each copper layer, grown by twice the largest clearance.
     */
    void buildScopeReach( const DRC_ITEM_SCOPE& aScope );

    /// True in a batch run; in a scoped run, true if a test of @a aItem can find an item of the scope
    bool canReachScope( const BOARD_ITEM* aItem ) const;

    /// True in a batch run, and in a scoped run for an item of the scope
    bool isScopeItem( const BOARD_ITEM* aItem ) const { return !m_scope || m_scope->Contains( aItem ); }

    /**
     * Which of the zones near an item to test it against.  In a batch run and for an item of the
     * scope, all of them.  For another item only the scope's own, since its tests against any
     * other zone can only find violations that do not involve the scope.
     */
    bool testsZone( bool aIsScopeItem, ZONE* aZone ) const { return aIsScopeItem || m_scope->Contains( aZone ); }

private:
    int            m_drcEpsilon;
    DRC_ZONE_INDEX m_zoneIndex;

    /// The scope of a scoped run, or nullptr in a batch run
    const DRC_ITEM_SCOPE* m_scope = nullptr;

    /// In a scoped run, the boxes of buildScopeReach()
    KIRTREE::PACKED_RTREE<size_t, int, 2> m_scopeReach;

    /// NPTH holes without a net drilled through own-footprint copper, by layer: that copper's net
    std::map<std::pair<const PAD*, PCB_LAYER_ID>, int> m_coveredHoleNets;
};


bool DRC_TEST_PROVIDER_COPPER_CLEARANCE::Run()
{
    m_board = m_drcEngine->GetBoard();

    if( m_board->m_DRCMaxClearance <= 0 )
    {
        REPORT_AUX( wxT( "No Clearance constraints found. Tests not run." ) );
        return true; // continue with other tests
    }

    m_drcEpsilon = m_board->GetDesignSettings().GetDRCEpsilon();

    struct SCOPE_GUARD
    {
        ~SCOPE_GUARD()
        {
            provider.m_scope = nullptr;
            provider.m_scopeReach = KIRTREE::PACKED_RTREE<size_t, int, 2>();
        }

        DRC_TEST_PROVIDER_COPPER_CLEARANCE& provider;
    } scopeGuard{ *this };

    PROF_TIMER stepTimer;

    auto traceStep = [&]( const wxChar* aStep )
    {
        wxLogTrace( traceDrcProfile, "DRC clearance step '%s' took %0.3f ms", aStep, stepTimer.msecs() );
        stepTimer.Start();
    };

    m_scope = m_drcEngine->GetItemScope();

    if( m_scope )
        buildScopeReach( *m_scope );

    traceStep( wxT( "scope reach" ) );

    struct ZONE_INDEX_GUARD
    {
        ~ZONE_INDEX_GUARD() { index.Clear(); }
        DRC_ZONE_INDEX& index;
    } zoneIndexGuard{ m_zoneIndex };

    m_zoneIndex.Build( m_board->m_DRCCopperZonesByLayer );

    struct COVERED_HOLES_GUARD
    {
        ~COVERED_HOLES_GUARD() { holes.clear(); }
        std::map<std::pair<const PAD*, PCB_LAYER_ID>, int>& holes;
    } coveredHolesGuard{ m_coveredHoleNets };

    if( !collectCoveredHoles() )
        return false; // DRC cancelled

    traceStep( wxT( "zone index and covered holes" ) );

    if( !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking track & via clearances..." ) ) )
            return false; // DRC cancelled

        testTrackClearances();
    }
    else if( !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking hole clearances..." ) ) )
            return false; // DRC cancelled

        testTrackClearances();
    }

    traceStep( wxT( "tracks" ) );

    if( !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking pad clearances..." ) ) )
            return false; // DRC cancelled

        testPadClearances();
    }
    else if( !m_drcEngine->IsErrorLimitExceeded( DRCE_SHORTING_ITEMS )
             || !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking pads..." ) ) )
            return false; // DRC cancelled

        testPadClearances();
    }

    traceStep( wxT( "pads" ) );

    if( !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking copper graphic clearances..." ) ) )
            return false; // DRC cancelled

        testGraphicClearances();
    }
    else if( !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE ) )
    {
        if( !reportPhase( _( "Checking copper graphic hole clearances..." ) ) )
            return false; // DRC cancelled

        testGraphicClearances();
    }

    traceStep( wxT( "graphics" ) );

    // Zone against zone and teardrop against zone name only zones
    if( !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE ) && ( !m_scope || m_scope->HasZones() ) )
    {
        if( !reportPhase( _( "Checking copper zone clearances..." ) ) )
            return false; // DRC cancelled

        testZonesToZones();

        if( !reportPhase( _( "Checking teardrop clearances..." ) ) )
            return false; // DRC cancelled

        testTeardropClearances();
        traceStep( wxT( "zones and teardrops" ) );
    }

    return !m_drcEngine->IsCancelled();
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::collectZonesNear( BOARD_ITEM* aItem, PCB_LAYER_ID aLayer,
                                                           std::vector<ZONE*>& aZones )
{
    aZones.clear();

    // Tested before the bounding box, which costs an effective-shape build for arcs
    if( !m_zoneIndex.HasLayer( aLayer ) )
        return;

    BOX2I query = aItem->GetBoundingBox();
    query.Inflate( m_board->m_DRCMaxClearance );

    m_zoneIndex.Query( aLayer, query, aZones );
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::buildScopeReach( const DRC_ITEM_SCOPE& aScope )
{
    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );
    KIRTREE::PACKED_RTREE<size_t, int, 2>::Builder builder;

    // One more than twice the clearance, so that boxes which only touch still count
    int reach = 2 * m_board->m_DRCMaxClearance + 1;

    for( BOARD_ITEM* item : aScope.GetItems() )
    {
        // A footprint has no copper of its own; the scope holds its pads, drawings and zones
        if( item->Type() == PCB_FOOTPRINT_T )
            continue;

        BOX2I box = item->GetBoundingBox();
        LSET  copperLayers = item->GetLayerSet() & boardCopperLayers;

        // As the copper tree has them: a pad's hole is in every copper layer
        if( item->Type() == PCB_PAD_T && static_cast<PAD*>( item )->HasHole() )
            copperLayers = boardCopperLayers;

        if( item->Type() != PCB_ZONE_T )
        {
            for( PCB_LAYER_ID layer : copperLayers )
            {
                if( std::shared_ptr<SHAPE> shape =
                            item->GetEffectiveShape( layer, FLASHING::DEFAULT, CLEARANCE_CONSTRAINT ) )
                {
                    box.Merge( shape->BBox() );
                }
            }
        }

        box.Inflate( reach );

        const int minimum[2] = { box.GetX(), box.GetY() };
        const int maximum[2] = { box.GetRight(), box.GetBottom() };
        builder.Add( minimum, maximum, 0 );
    }

    m_scopeReach = builder.Build();
}


bool DRC_TEST_PROVIDER_COPPER_CLEARANCE::canReachScope( const BOARD_ITEM* aItem ) const
{
    if( !m_scope )
        return true;

    if( m_scope->Contains( aItem ) )
        return true;

    BOX2I     box = aItem->GetBoundingBox();
    const int minimum[2] = { box.GetX(), box.GetY() };
    const int maximum[2] = { box.GetRight(), box.GetBottom() };
    bool      found = false;

    auto visitor = [&]( size_t ) -> bool
    {
        found = true;
        return false;
    };

    m_scopeReach.Search( minimum, maximum, visitor );
    return found;
}


bool DRC_TEST_PROVIDER_COPPER_CLEARANCE::testSingleLayerItemAgainstItem( BOARD_ITEM* item, SHAPE* itemShape,
                                                                         PCB_LAYER_ID layer, BOARD_ITEM* other,
                                                                         SHAPE*          aPreparedOther,
                                                                         REPORTED_PAIRS* aReported )
{
    bool           testClearance = !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE );
    bool           testShorting = !m_drcEngine->IsErrorLimitExceeded( DRCE_SHORTING_ITEMS );
    bool           testHoles = !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE );
    DRC_CONSTRAINT constraint;
    int            clearance = -1;
    int            actual;
    VECTOR2I       pos;
    bool           has_error = false;
    NETINFO_ITEM*  itemNet = nullptr;
    NETINFO_ITEM*  otherNet = nullptr;

    // The items are reordered below
    const BOARD_ITEM* partner = other;

    if( item->IsConnected() )
        itemNet = static_cast<BOARD_CONNECTED_ITEM*>( item )->GetNet();

    if( other->IsConnected() )
        otherNet = static_cast<BOARD_CONNECTED_ITEM*>( other )->GetNet();

    if( itemNet == otherNet )
        testClearance = testShorting = false;

    std::shared_ptr<SHAPE> otherShape_shared_ptr;

    if( other->Type() == PCB_PAD_T )
    {
        PAD* pad = static_cast<PAD*>( other );

        if( !pad->FlashLayer( layer ) )
        {
            if( pad->GetAttribute() == PAD_ATTRIB::NPTH )
                testClearance = testShorting = false;

            otherShape_shared_ptr = pad->GetEffectiveHoleShape( layer, HOLE_CLEARANCE_CONSTRAINT );
        }
    }
    else if( other->Type() == PCB_VIA_T )
    {
        PCB_VIA* via = static_cast<PCB_VIA*>( other );

        if( !via->FlashLayer( layer ) )
            otherShape_shared_ptr = via->GetEffectiveHoleShape( layer, HOLE_CLEARANCE_CONSTRAINT );
    }

    // The explicit hole shape, where one was selected above, still outranks the prepared parent
    SHAPE* otherShape = otherShape_shared_ptr ? otherShape_shared_ptr.get() : aPreparedOther;

    // Collide (and generate violations) based on a well-defined order so that exclusion checking
    // against previously-generated violations will work.
    if( item->m_Uuid > other->m_Uuid )
    {
        std::swap( item, other );
        std::swap( itemShape, otherShape );
        std::swap( itemNet, otherNet );
    }

    if( testClearance || testShorting )
    {
        constraint = m_drcEngine->EvalRules( CLEARANCE_CONSTRAINT, item, other, layer );
        clearance = constraint.GetValue().Min();
    }

    if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance > 0 )
    {
        // Special processing for track:track intersections
        if( item->Type() == PCB_TRACE_T && other->Type() == PCB_TRACE_T )
        {
            PCB_TRACK* track = static_cast<PCB_TRACK*>( item );
            PCB_TRACK* otherTrack = static_cast<PCB_TRACK*>( other );

            SEG trackSeg( track->GetStart(), track->GetEnd() );
            SEG otherSeg( otherTrack->GetStart(), otherTrack->GetEnd() );

            // A track of no length is a dot of copper, which the collision test below handles
            const bool isDot = trackSeg.A == trackSeg.B || otherSeg.A == otherSeg.B;

            if( OPT_VECTOR2I intersection = isDot ? std::nullopt : trackSeg.Intersect( otherSeg ) )
            {
                std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_TRACKS_CROSSING );
                drcItem->SetItems( item, other );
                drcItem->SetViolatingRule( constraint.GetParentRule() );
                reportTwoPointGeometry( drcItem, *intersection, *intersection, *intersection, layer );
                return false;
            }
        }

        if( itemShape->Collide( otherShape, sub_e( clearance ), &actual, &pos ) )
        {
            if( ( itemNet && m_drcEngine->IsNetTieExclusion( itemNet->GetNetCode(), layer, pos, other ) )
                || ( otherNet && m_drcEngine->IsNetTieExclusion( otherNet->GetNetCode(), layer, pos, item ) ) )
            {
                // Collision occurred as a copper item entered a pad marked as a net-tie.  We allow
                // these regardless of which side DRC happened to test first.
            }
            else if( actual == 0 && otherNet && testShorting )
            {
                int itemNetCode = itemNet ? itemNet->GetNetCode() : 0;
                int otherNetCode = otherNet ? otherNet->GetNetCode() : 0;

                std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_SHORTING_ITEMS );
                drcItem->SetErrorDetail( wxString::Format( _( "(nets %s and %s)" ),
                                                           itemNetCode ? itemNet->GetNetname() : _( "<no net>" ),
                                                           otherNetCode ? otherNet->GetNetname() : _( "<no net>" ) ) );
                drcItem->SetItems( item, other );

                if( isFirstReport( aReported, partner, nullptr, DRCE_SHORTING_ITEMS, 0, 0, constraint.GetSeverity() ) )
                    reportTwoPointGeometry( drcItem, pos, pos, pos, layer );

                has_error = true;

                if( !m_drcEngine->GetReportAllTrackErrors() )
                    return false;
            }
            else if( testClearance )
            {
                std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
                drcItem->SetErrorDetail(
                        formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), clearance, actual ) );
                drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
                drcItem->SetItems( item, other );
                drcItem->SetViolatingRule( constraint.GetParentRule() );

                if( isFirstReport( aReported, partner, nullptr, DRCE_CLEARANCE, clearance, actual,
                                   constraint.GetSeverity() ) )
                {
                    reportTwoShapeGeometry( drcItem, pos, itemShape, otherShape, layer, actual );
                }

                has_error = true;

                if( !m_drcEngine->GetReportAllTrackErrors() )
                    return false;
            }
        }
    }

    if( testHoles && ( item->HasHole() || other->HasHole() ) )
    {
        std::array<BOARD_ITEM*, 2>   a{ item, other };
        std::array<BOARD_ITEM*, 2>   b{ other, item };
        std::array<NETINFO_ITEM*, 2> b_net{ otherNet, itemNet };
        std::array<SHAPE*, 2>        a_shape{ itemShape, otherShape };

        for( size_t ii = 0; ii < 2; ++ii )
        {
            std::shared_ptr<SHAPE> holeShape;

            if( b[ii]->Type() == PCB_VIA_T )
            {
                if( b[ii]->GetLayerSet().Contains( layer ) )
                    holeShape = b[ii]->GetEffectiveHoleShape( layer, HOLE_CLEARANCE_CONSTRAINT );
                else
                    continue;
            }
            else
            {
                if( b[ii]->HasHole() )
                    holeShape = b[ii]->GetEffectiveHoleShape( layer, HOLE_CLEARANCE_CONSTRAINT );
                else
                    continue;
            }

            const int netcode = b_net[ii] ? b_net[ii]->GetNetCode() : 0;

            // Footprint-internal net-tie pads can be left unassigned, so net code 0 must be
            // tested too. For example, a net tie that connects across two layers by a PTH
            // pad that isn't connected to the external nets directly.
            if( m_drcEngine->IsNetTieExclusion( netcode, layer, holeShape->Centre(), a[ii] ) )
                continue;

            constraint = m_drcEngine->EvalRules( HOLE_CLEARANCE_CONSTRAINT, b[ii], a[ii], layer );
            clearance = constraint.GetValue().Min();

            // testPadAgainstItem() reports a via's hole too near a pad, but only for a clearance above zero
            if( b[ii]->Type() == PCB_VIA_T && a[ii]->Type() == PCB_PAD_T && clearance > 0 )
                continue;

            // Test for hole to item clearance even if clearance is 0, because the item cannot be
            // inside (or intersect) the hole.
            if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE )
            {
                if( a_shape[ii]->Collide( holeShape.get(), sub_e( clearance ), &actual, &pos ) )
                {
                    std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_HOLE_CLEARANCE );
                    drcItem->SetErrorDetail( formatMsg( clearance ? _( "(%s clearance %s; actual %s)" )
                                                                  : _( "(%s clearance %s; actual < 0)" ),
                                                        constraint.GetName(), clearance, actual ) );
                    drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
                    drcItem->SetItems( a[ii], b[ii] );
                    drcItem->SetViolatingRule( constraint.GetParentRule() );

                    if( isFirstReport( aReported, partner, b[ii], DRCE_HOLE_CLEARANCE, clearance, actual,
                                       constraint.GetSeverity() ) )
                    {
                        reportTwoShapeGeometry( drcItem, pos, a_shape[ii], holeShape.get(), layer, actual );
                    }

                    return false;
                }
            }
        }
    }

    return !has_error;
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testItemAgainstZone( BOARD_ITEM* aItem, ZONE* aZone, PCB_LAYER_ID aLayer )
{
    if( !aZone->GetLayerSet().test( aLayer ) )
        return;

    if( aZone->GetNetCode() && aItem->IsConnected() )
    {
        if( aZone->GetNetCode() == effectiveNetCode( aItem, aLayer ) )
            return;
    }

    BOX2I itemBBox = aItem->GetBoundingBox();
    BOX2I worstCaseBBox = itemBBox;

    worstCaseBBox.Inflate( m_board->m_DRCMaxClearance );

    if( !worstCaseBBox.Intersects( aZone->GetBoundingBox() ) )
        return;

    FOOTPRINT* parentFP = aItem->GetParentFootprint();

    // Ignore graphic items which implement a net-tie to the zone's net on the layer being tested.
    if( parentFP && parentFP->IsNetTie() && dynamic_cast<PCB_SHAPE*>( aItem ) )
    {
        std::set<PAD*> allowedNetTiePads;

        for( PAD* pad : parentFP->Pads() )
        {
            if( pad->GetNetCode() == aZone->GetNetCode() && aZone->GetNetCode() != 0 )
            {
                if( pad->IsOnLayer( aLayer ) )
                    allowedNetTiePads.insert( pad );

                for( PAD* other : parentFP->GetNetTiePads( pad ) )
                {
                    if( other->IsOnLayer( aLayer ) )
                        allowedNetTiePads.insert( other );
                }
            }
        }

        if( !allowedNetTiePads.empty() )
        {
            std::shared_ptr<SHAPE> itemShape = aItem->GetEffectiveShape();

            for( PAD* pad : allowedNetTiePads )
            {
                if( pad->GetBoundingBox( aLayer ).Intersects( itemBBox )
                    && pad->GetEffectiveShape( aLayer )->Collide( itemShape.get() ) )
                {
                    return;
                }
            }
        }
    }

    bool testClearance = !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE );
    bool testHoles = !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE );

    if( !testClearance && !testHoles )
        return;

    DRC_RTREE* zoneTree = m_board->GetCopperZoneRTree( aZone );

    if( !zoneTree )
        return;

    DRC_CONSTRAINT constraint;
    int            clearance = -1;
    int            actual;
    VECTOR2I       pos;

    if( aItem->Type() == PCB_PAD_T )
    {
        PAD* pad = static_cast<PAD*>( aItem );
        bool flashedPad = pad->FlashLayer( aLayer );
        bool platedHole = pad->HasHole() && pad->GetAttribute() == PAD_ATTRIB::PTH;

        if( !flashedPad && !platedHole )
            testClearance = false;
    }

    if( testClearance )
    {
        constraint = m_drcEngine->EvalRules( CLEARANCE_CONSTRAINT, aItem, aZone, aLayer );
        clearance = constraint.GetValue().Min();
    }

    if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance > 0 )
    {
        std::shared_ptr<SHAPE> itemShape = aItem->GetEffectiveShape( aLayer, FLASHING::DEFAULT );

        if( zoneTree->QueryColliding( itemBBox, itemShape.get(), aLayer, sub_e( clearance ), &actual, &pos ) )
        {
            std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
            drcItem->SetErrorDetail(
                    formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), clearance, actual ) );
            drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
            drcItem->SetItems( aItem, aZone );
            drcItem->SetViolatingRule( constraint.GetParentRule() );
            reportTwoItemGeometry( drcItem, pos, aItem, aZone, aLayer, actual );
        }
    }

    if( testHoles && aItem->HasHole() )
    {
        std::shared_ptr<SHAPE> holeShape;

        if( aItem->Type() == PCB_VIA_T )
        {
            if( aItem->GetLayerSet().Contains( aLayer ) )
                holeShape = aItem->GetEffectiveHoleShape( aLayer, HOLE_CLEARANCE_CONSTRAINT );
        }
        else
        {
            holeShape = aItem->GetEffectiveHoleShape( aLayer, HOLE_CLEARANCE_CONSTRAINT );
        }

        if( holeShape )
        {
            constraint = m_drcEngine->EvalRules( HOLE_CLEARANCE_CONSTRAINT, aItem, aZone, aLayer );
            clearance = constraint.GetValue().Min();

            if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance > 0 )
            {
                if( zoneTree->QueryColliding( itemBBox, holeShape.get(), aLayer, sub_e( clearance ), &actual, &pos ) )
                {
                    std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_HOLE_CLEARANCE );
                    drcItem->SetErrorDetail(
                            formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), clearance, actual ) );
                    drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
                    drcItem->SetItems( aItem, aZone );
                    drcItem->SetViolatingRule( constraint.GetParentRule() );

                    std::shared_ptr<SHAPE> zoneShape = aZone->GetEffectiveShape( aLayer );
                    reportTwoShapeGeometry( drcItem, pos, holeShape.get(), zoneShape.get(), aLayer, actual );
                }
            }
        }
    }
}


/*
 * We have to special-case knockout text as it's most often knocked-out of a zone, so it's
 * presumed to collide with one.  However, if it collides with more than one, and they have
 * different nets, then we have a short.
 */
void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testKnockoutTextAgainstZone( BOARD_ITEM* aText, NETINFO_ITEM** aInheritedNet,
                                                                      ZONE* aZone )
{
    bool testClearance = !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE );
    bool testShorts = !m_drcEngine->IsErrorLimitExceeded( DRCE_SHORTING_ITEMS );

    if( !testClearance && !testShorts )
        return;

    PCB_LAYER_ID layer = aText->GetLayer();

    if( !aZone->GetLayerSet().test( layer ) )
        return;

    BOX2I itemBBox = aText->GetBoundingBox();
    BOX2I worstCaseBBox = itemBBox;

    worstCaseBBox.Inflate( m_board->m_DRCMaxClearance );

    if( !worstCaseBBox.Intersects( aZone->GetBoundingBox() ) )
        return;

    DRC_RTREE* zoneTree = m_board->GetCopperZoneRTree( aZone );

    if( !zoneTree )
        return;

    std::shared_ptr<SHAPE> itemShape = aText->GetEffectiveShape( layer, FLASHING::DEFAULT );

    if( *aInheritedNet == nullptr )
    {
        if( zoneTree->QueryColliding( itemBBox, itemShape.get(), layer ) )
            *aInheritedNet = aZone->GetNet();
    }

    if( *aInheritedNet == aZone->GetNet() )
        return;

    DRC_CONSTRAINT constraint = m_drcEngine->EvalRules( CLEARANCE_CONSTRAINT, aText, aZone, layer );
    int            clearance = constraint.GetValue().Min();
    int            actual;
    VECTOR2I       pos;

    if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance >= 0 )
    {
        if( zoneTree->QueryColliding( itemBBox, itemShape.get(), layer, sub_e( clearance ), &actual, &pos ) )
        {
            std::shared_ptr<DRC_ITEM> drcItem;

            if( testShorts && actual == 0 && *aInheritedNet )
            {
                int             inheritedNetCode = ( *aInheritedNet )->GetNetCode();
                const wxString& inheritedNetname = ( *aInheritedNet )->GetNetname();
                int             zoneNetCode = aZone->GetNetCode();

                drcItem = DRC_ITEM::Create( DRCE_SHORTING_ITEMS );
                drcItem->SetErrorDetail( wxString::Format( _( "(nets %s and %s)" ),
                                                           inheritedNetCode ? inheritedNetname : _( "<no net>" ),
                                                           zoneNetCode ? aZone->GetNetname() : _( "<no net>" ) ) );
            }
            else
            {
                drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
                drcItem->SetErrorDetail(
                        formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), clearance, actual ) );
                drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
            }

            drcItem->SetItems( aText, aZone );
            drcItem->SetViolatingRule( constraint.GetParentRule() );
            reportTwoItemGeometry( drcItem, pos, aText, aZone, layer, actual );
        }
    }
}


std::map<const BOARD_ITEM*, int> DRC_TEST_PROVIDER_COPPER_CLEARANCE::findFreePadNets() const
{
    std::map<const BOARD_ITEM*, int> nets;
    const LSET                       copperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        for( PAD* pad : footprint->Pads() )
        {
            if( !pad->IsFreePad() )
                continue;

            const BOARD_ITEM* first = nullptr;

            for( PCB_LAYER_ID layer : LSET( pad->GetLayerSet() & copperLayers ) )
            {
                std::shared_ptr<SHAPE> padShape = pad->GetEffectiveShape( layer );

                m_board->m_CopperItemRTreeCache->QueryCollidingPreparedCopper(
                        pad, padShape, layer,
                        [&]( BOARD_ITEM* other ) -> bool
                        {
                            const KICAD_T type = other->Type();

                            return ( type == PCB_TRACE_T || type == PCB_ARC_T || type == PCB_VIA_T )
                                   && static_cast<PCB_TRACK*>( other )->GetNetCode() != pad->GetNetCode();
                        },
                        [&]( BOARD_ITEM* other, const std::shared_ptr<SHAPE>& ) -> bool
                        {
                            if( !first || other->m_Uuid < first->m_Uuid )
                            {
                                first = other;
                                nets[pad] = static_cast<PCB_TRACK*>( other )->GetNetCode();
                            }

                            return true;
                        },
                        0, true );
            }
        }
    }

    return nets;
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testTrackClearances()
{
    const std::map<const BOARD_ITEM*, int> freePadNets = findFreePadNets();
    std::atomic<size_t>                    done( 0 );
    std::vector<PCB_TRACK*>                tracks;

    for( PCB_TRACK* track : m_board->Tracks() )
    {
        if( canReachScope( track ) )
            tracks.push_back( track );
    }

    size_t count = tracks.size();

    REPORT_AUX( wxString::Format( wxT( "Testing %zu tracks & vias..." ), count ) );

    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );

    auto testTrack = [&]( const int trackIdx )
    {
        // A cancelled run drains the tasks it submitted: each must cost nothing
        if( m_drcEngine->IsCancelled() )
            return;

        PCB_TRACK*         track = tracks[trackIdx];
        std::vector<ZONE*> zones;
        bool               isOwn = isScopeItem( track );

        // Outside the scope a track looks only for the scope's items, unless it stops at its
        // first error: which error that is depends on the items outside the scope too
        bool onlyScopeItems = !isOwn && m_drcEngine->GetReportAllTrackErrors();

        // A via meets pads and other vias again on every layer it crosses
        REPORTED_PAIRS reported;

        for( PCB_LAYER_ID layer : LSET( track->GetLayerSet() & boardCopperLayers ) )
        {
            std::shared_ptr<SHAPE> trackShape = track->GetEffectiveShape( layer );

            m_board->m_CopperItemRTreeCache->QueryCollidingPreparedCopper(
                    track, trackShape, layer,
                    // Filter:
                    [&]( BOARD_ITEM* other ) -> bool
                    {
                        if( onlyScopeItems && !m_scope->Contains( other ) )
                            return false;

                        if( other->IsConnected() && effectiveNetCode( other, layer ) == track->GetNetCode() )
                        {
                            return false;
                        }

                        // Dedup on UUID, not heap address, so that exclusion checking
                        // against previously-generated violations will work
                        KICAD_T otherType = other->Type();

                        if( ( otherType == PCB_TRACE_T || otherType == PCB_ARC_T || otherType == PCB_VIA_T )
                            && track->m_Uuid > other->m_Uuid )
                        {
                            return false;
                        }

                        return true;
                    },
                    // Visitor:
                    [&]( BOARD_ITEM* other, const std::shared_ptr<SHAPE>& aPreparedOther ) -> bool
                    {
                        if( m_drcEngine->IsCancelled() )
                            return false;

                        // A free pad is of the net which takes it, for all of that net's copper
                        if( auto it = freePadNets.find( other );
                            it != freePadNets.end() && it->second == track->GetNetCode() )
                        {
                            return true;
                        }

                        const bool isViaPair = track->Type() == PCB_VIA_T
                                               && ( other->Type() == PCB_VIA_T || other->Type() == PCB_PAD_T );

                        if( !testSingleLayerItemAgainstItem( track, trackShape.get(), layer, other,
                                                             aPreparedOther.get(), isViaPair ? &reported : nullptr ) )
                        {
                            if( !m_drcEngine->GetReportAllTrackErrors() )
                                return false;
                        }

                        return !m_drcEngine->IsCancelled();
                    },
                    m_board->m_DRCMaxClearance, true );

            collectZonesNear( track, layer, zones );

            for( ZONE* zone : zones )
            {
                if( !testsZone( isOwn, zone ) )
                    continue;

                testItemAgainstZone( track, zone, layer );

                if( m_drcEngine->IsCancelled() )
                    break;
            }
        }

        done.fetch_add( 1 );
    };

    thread_pool& tp = m_drcEngine->GetThreadPool();

    // Handing a task to the pool for each of tens of thousands of tracks takes the thread that submits them longer than
    // the interval between two reports of progress, and a block of tracks balances as well
    const size_t blocks = std::min<size_t>( tracks.size(), 16 * tp.get_thread_count() );
    auto         track_futures = tp.submit_loop( 0, tracks.size(), testTrack, blocks, m_drcEngine->GetPoolPriority() );

    while( done < count )
    {
        reportProgress( done, count );

        if( m_drcEngine->IsCancelled() )
        {
            // Wait for the submitted loop tasks to finish
            track_futures.wait();
            break;
        }

        track_futures.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) );
    }
}


/**
 * A non-plated hole drilled entirely inside copper of a pad of its own footprint, such as a ring
 * around a mounting hole, is how the footprint is made rather than a clearance violation: the
 * hole is not plated, so it connects that copper to nothing.  Not being numbered, the hole cannot
 * share the copper's pad number or keep its net, so this is the only thing that ties them.
 */
static bool isHoleUnderOwnCopper( const PAD* aHole, const PAD* aCopper, PCB_LAYER_ID aLayer )
{
    if( aHole->GetAttribute() != PAD_ATTRIB::NPTH || !aHole->HasHole() )
        return false;

    if( !aHole->GetParentFootprint() || aHole->GetParentFootprint() != aCopper->GetParentFootprint() )
        return false;

    if( !aCopper->IsOnLayer( aLayer ) || !aCopper->FlashLayer( aLayer ) )
        return false;

    SHAPE_POLY_SET hole;
    SHAPE_POLY_SET copper;

    aHole->TransformHoleToPolygon( hole, 0, ARC_HIGH_DEF, ERROR_OUTSIDE );
    aCopper->TransformShapeToPolygon( copper, aLayer, 0, ARC_HIGH_DEF, ERROR_INSIDE );

    hole.BooleanSubtract( copper );
    return hole.IsEmpty();
}


bool DRC_TEST_PROVIDER_COPPER_CLEARANCE::collectCoveredHoles()
{
    m_coveredHoleNets.clear();

    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );

    // The kept holes are the ones of the tree the run reads: with none, nothing is kept
    const bool isKept = m_board->m_CopperItemRTreeCache != nullptr;

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        if( !m_drcEngine->PulseProgress() )
            return false;

        std::vector<BOARD::DRC_COVERED_HOLE>        computed;
        const std::vector<BOARD::DRC_COVERED_HOLE>* covered = nullptr;

        if( auto kept = m_board->m_DRCCoveredHoles.find( footprint );
            isKept && kept != m_board->m_DRCCoveredHoles.end() )
            covered = &kept->second;

        if( !covered )
        {
            bool hasHole = false;

            for( PAD* hole : footprint->Pads() )
            {
                if( hole->GetAttribute() == PAD_ATTRIB::NPTH && hole->HasHole() )
                {
                    hasHole = true;
                    break;
                }
            }

            if( !hasHole )
                continue;

            // Whatever the net: a hole's net and its copper's are read below, when the run starts
            for( PAD* hole : footprint->Pads() )
            {
                if( hole->GetAttribute() != PAD_ATTRIB::NPTH || !hole->HasHole() )
                    continue;

                for( PAD* copper : footprint->Pads() )
                {
                    if( copper == hole )
                        continue;

                    for( PCB_LAYER_ID layer : LSET( copper->GetLayerSet() & boardCopperLayers ) )
                    {
                        if( !isHoleUnderOwnCopper( hole, copper, layer ) )
                            continue;

                        auto entry = std::find_if( computed.begin(), computed.end(),
                                                   [&]( const BOARD::DRC_COVERED_HOLE& aEntry )
                                                   {
                                                       return aEntry.m_hole == hole && aEntry.m_layer == layer;
                                                   } );

                        if( entry == computed.end() )
                        {
                            computed.push_back( { hole, layer, {} } );
                            entry = std::prev( computed.end() );
                        }

                        entry->m_copper.push_back( copper );
                    }
                }
            }

            if( isKept )
            {
                covered = &( m_board->m_DRCCoveredHoles[footprint] = std::move( computed ) );
            }
            else
            {
                covered = &computed;
            }
        }

        for( const BOARD::DRC_COVERED_HOLE& entry : *covered )
        {
            if( entry.m_hole->GetNetCode() != 0 )
                continue;

            // A scoped run reads the net of no hole beyond the scope's reach: an item outside the
            // scope reads only the nets of the scope's items, and an item of the scope only those
            // of the items its own queries find.  Not so for a track that stops at its first error,
            // which looks at everything near it.
            if( m_drcEngine->GetReportAllTrackErrors() && !canReachScope( entry.m_hole ) )
                continue;

            for( const PAD* copper : entry.m_copper )
            {
                if( copper->GetNetCode() != 0 )
                {
                    m_coveredHoleNets[{ entry.m_hole, entry.m_layer }] = copper->GetNetCode();
                    break;
                }
            }
        }
    }

    return true;
}


int DRC_TEST_PROVIDER_COPPER_CLEARANCE::effectiveNetCode( const BOARD_ITEM* aItem, PCB_LAYER_ID aLayer ) const
{
    if( aItem->Type() == PCB_PAD_T && !m_coveredHoleNets.empty() )
    {
        auto it = m_coveredHoleNets.find( { static_cast<const PAD*>( aItem ), aLayer } );

        if( it != m_coveredHoleNets.end() )
            return it->second;
    }

    return aItem->IsConnected() ? static_cast<const BOARD_CONNECTED_ITEM*>( aItem )->GetNetCode() : 0;
}


bool DRC_TEST_PROVIDER_COPPER_CLEARANCE::testPadAgainstItem( PAD* pad, const std::shared_ptr<SHAPE>& padShape,
                                                             PCB_LAYER_ID aLayer, BOARD_ITEM* other,
                                                             SHAPE* aPreparedOther, REPORTED_PAIRS* aReported )
{
    bool testClearance = !m_drcEngine->IsErrorLimitExceeded( DRCE_CLEARANCE );
    bool testShorting = !m_drcEngine->IsErrorLimitExceeded( DRCE_SHORTING_ITEMS );
    bool testHoles = !m_drcEngine->IsErrorLimitExceeded( DRCE_HOLE_CLEARANCE );

    // Disable some tests for net-tie objects in a footprint
    if( other->GetParent() == pad->GetParent() )
    {
        FOOTPRINT*              fp = pad->GetParentFootprint();
        std::map<wxString, int> padToNetTieGroupMap = fp->MapPadNumbersToNetTieGroups();
        int                     padGroupIdx = padToNetTieGroupMap[pad->GetNumber()];

        if( other->Type() == PCB_PAD_T )
        {
            PAD* otherPad = static_cast<PAD*>( other );

            if( padGroupIdx >= 0 && padGroupIdx == padToNetTieGroupMap[otherPad->GetNumber()] )
                testClearance = testShorting = false;

            if( pad->SameLogicalPadAs( otherPad ) )
                testHoles = false;

            if( isHoleUnderOwnCopper( pad, otherPad, aLayer ) || isHoleUnderOwnCopper( otherPad, pad, aLayer ) )
            {
                testHoles = false;
            }
        }

        if( other->Type() == PCB_SHAPE_T && padGroupIdx >= 0 )
            testClearance = testShorting = false;
    }

    BOARD_CONNECTED_ITEM* otherCItem = other->IsConnected() ? static_cast<BOARD_CONNECTED_ITEM*>( other ) : nullptr;
    PAD*                  otherPad = nullptr;
    PCB_VIA*              otherVia = nullptr;

    if( other->Type() == PCB_PAD_T )
        otherPad = static_cast<PAD*>( other );

    if( other->Type() == PCB_VIA_T )
        otherVia = static_cast<PCB_VIA*>( other );

    if( !IsCopperLayer( aLayer ) )
        testClearance = testShorting = false;

    // A NPTH has no cylinder, but it may still have pads on some layers
    if( pad->GetAttribute() == PAD_ATTRIB::NPTH && !pad->FlashLayer( aLayer ) )
        testClearance = testShorting = false;

    if( otherPad && otherPad->GetAttribute() == PAD_ATTRIB::NPTH && !otherPad->FlashLayer( aLayer ) )
        testClearance = testShorting = false;

    // Track clearances are tested in testTrackClearances()
    if( other->Type() == PCB_TRACE_T || other->Type() == PCB_ARC_T || other->Type() == PCB_VIA_T )
        testClearance = testShorting = false;

    // Graphic clearances are tested in testGraphicClearances()
    if( other->Type() == PCB_SHAPE_T || other->Type() == PCB_TEXTBOX_T )
        testClearance = testShorting = false;

    int padNet = pad->GetNetCode();
    int otherNet = otherCItem ? otherCItem->GetNetCode() : 0;

    // Other objects of the same (defined) net get a waiver on clearance and hole tests.  An NPTH
    // hole drilled through a pad of its own footprint is of that pad's net here.
    int otherTestedNet = otherCItem ? effectiveNetCode( other, aLayer ) : 0;

    if( otherTestedNet && otherTestedNet == effectiveNetCode( pad, aLayer ) )
    {
        testClearance = testShorting = false;
        testHoles = false;
    }

    if( !( pad->GetDrillSize().x > 0 ) && !( otherPad && otherPad->GetDrillSize().x > 0 )
        && !( otherVia && otherVia->GetDrill() > 0 ) )
    {
        testHoles = false;
    }

    if( !testClearance && !testShorting && !testHoles )
        return true;

    SHAPE*         otherShape = aPreparedOther;
    DRC_CONSTRAINT constraint;
    int            clearance = 0;
    int            actual = 0;
    VECTOR2I       pos;
    bool           has_error = false;

    if( otherPad && pad->SameLogicalPadAs( otherPad ) )
    {
        // If pads are equivalent (ie: from the same footprint with the same pad number)...
        // ... and have "real" nets...
        // then they must be the same net
        if( testShorting )
        {
            if( pad->GetNetCode() == 0 || pad->GetNetCode() == otherPad->GetNetCode() )
                return true;

            if( pad->GetShortNetname().StartsWith( wxS( "unconnected-(" ) )
                && otherPad->GetShortNetname().StartsWith( wxS( "unconnected-(" ) ) )
            {
                return true;
            }

            std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_SHORTING_ITEMS );
            drcItem->SetErrorDetail( wxString::Format( _( "(nets %s and %s)" ),
                                                       padNet ? pad->GetNetname() : _( "<no net>" ),
                                                       otherNet ? otherPad->GetNetname() : _( "<no net>" ) ) );

            drcItem->SetItems( pad, otherPad );

            if( isFirstReport( aReported, other, nullptr, DRCE_SHORTING_ITEMS, 0, 0, RPT_SEVERITY_UNDEFINED ) )
                reportViolation( drcItem, otherPad->GetPosition(), aLayer );

            has_error = true;
        }

        return !has_error;
    }

    if( testClearance || testShorting )
    {
        constraint = m_drcEngine->EvalRules( CLEARANCE_CONSTRAINT, pad, other, aLayer );
        clearance = constraint.GetValue().Min();

        if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance > 0 )
        {
            if( padShape->Collide( otherShape, sub_e( clearance ), &actual, &pos ) )
            {
                if( m_drcEngine->IsNetTieExclusion( pad->GetNetCode(), aLayer, pos, other ) )
                {
                    // Pads connected to pads of a net-tie footprint are allowed to collide
                    // with the net-tie footprint's graphics.
                }
                else if( actual == 0 && padNet && otherNet && testShorting )
                {
                    std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_SHORTING_ITEMS );
                    drcItem->SetErrorDetail( wxString::Format( _( "(nets %s and %s)" ),
                                                               padNet ? pad->GetNetname() : _( "<no net>" ),
                                                               otherNet ? otherPad->GetNetname() : _( "<no net>" ) ) );
                    drcItem->SetItems( pad, other );

                    if( isFirstReport( aReported, other, nullptr, DRCE_SHORTING_ITEMS, 0, 0,
                                       constraint.GetSeverity() ) )
                    {
                        reportTwoPointGeometry( drcItem, pos, pos, pos, aLayer );
                    }

                    has_error = true;
                    testHoles = false; // No need for multiple violations
                }
                else if( testClearance )
                {
                    std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
                    drcItem->SetErrorDetail(
                            formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), clearance, actual ) );
                    drcItem->SetMeasurement( DRC_MEASUREMENT( clearance, actual ) );
                    drcItem->SetItems( pad, other );
                    drcItem->SetViolatingRule( constraint.GetParentRule() );

                    if( isFirstReport( aReported, other, nullptr, DRCE_CLEARANCE, clearance, actual,
                                       constraint.GetSeverity() ) )
                    {
                        reportTwoItemGeometry( drcItem, pos, pad, other, aLayer, actual );
                    }

                    has_error = true;
                    testHoles = false; // No need for multiple violations
                }
            }
        }
    }

    auto doTestHole = [&]( BOARD_ITEM* item, const SHAPE* shape, BOARD_ITEM* otherItem,
                           const std::shared_ptr<SHAPE>& aOtherShape, int aClearance )
    {
        if( shape->Collide( aOtherShape.get(), sub_e( aClearance ), &actual, &pos ) )
        {
            std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_HOLE_CLEARANCE );
            drcItem->SetErrorDetail(
                    formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(), aClearance, actual ) );
            drcItem->SetMeasurement( DRC_MEASUREMENT( aClearance, actual ) );
            drcItem->SetItems( item, otherItem );
            drcItem->SetViolatingRule( constraint.GetParentRule() );

            // The hole is the second item's, as in testSingleLayerItemAgainstItem()
            if( isFirstReport( aReported, other, otherItem, DRCE_HOLE_CLEARANCE, aClearance, actual,
                               constraint.GetSeverity() ) )
            {
                reportTwoShapeGeometry( drcItem, pos, shape, aOtherShape.get(), aLayer, actual );
            }

            has_error = true;
            testHoles = false; // No need for multiple violations
        }
    };

    if( testHoles )
    {
        constraint = m_drcEngine->EvalRules( HOLE_CLEARANCE_CONSTRAINT, pad, other, aLayer );

        if( constraint.GetSeverity() == RPT_SEVERITY_IGNORE )
            testHoles = false;
    }

    if( testHoles && otherPad && otherPad->HasHole() && pad->FlashLayer( aLayer ) )
    {
        clearance = constraint.GetValue().Min();

        if( clearance > 0 )
        {
            doTestHole( pad, padShape.get(), otherPad,
                        otherPad->GetEffectiveHoleShape( aLayer, HOLE_CLEARANCE_CONSTRAINT ), clearance );
        }
    }

    // Pad pairs are deduplicated by UUID order in testPadClearances.
    // Run the swapped direction so we don't miss any violations.
    if( testHoles && pad->HasHole() && otherPad && otherPad->FlashLayer( aLayer ) )
    {
        clearance = constraint.GetValue().Min();

        if( clearance > 0 )
        {
            doTestHole( otherPad, otherShape, pad, pad->GetEffectiveHoleShape( aLayer, HOLE_CLEARANCE_CONSTRAINT ),
                        clearance );
        }
    }

    if( testHoles && otherVia && otherVia->HasHole() )
    {
        clearance = constraint.GetValue().Min();

        if( !otherVia->IsOnLayer( aLayer ) )
            clearance = 0;

        if( clearance > 0 )
        {
            doTestHole( pad, padShape.get(), otherVia,
                        otherVia->GetEffectiveHoleShape( aLayer, HOLE_CLEARANCE_CONSTRAINT ), clearance );
        }
    }

    return !has_error;
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testPadClearances()
{
    thread_pool&        tp = m_drcEngine->GetThreadPool();
    std::atomic<size_t> done( 1 );

    LSET boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );

    const auto fp_check = [&]( size_t ii )
    {
        if( m_drcEngine->IsCancelled() )
            return;

        FOOTPRINT*         footprint = m_board->Footprints()[ii];
        std::vector<ZONE*> zones;

        for( PAD* pad : footprint->Pads() )
        {
            if( !canReachScope( pad ) )
                continue;

            // Outside the scope a pad looks only for the scope's items
            bool isOwn = isScopeItem( pad );

            // A through pad meets other pads and vias again on every layer they share
            REPORTED_PAIRS reported;

            for( PCB_LAYER_ID layer : LSET( pad->GetLayerSet() & boardCopperLayers ) )
            {
                if( m_drcEngine->IsCancelled() )
                    return;

                std::shared_ptr<SHAPE> padShape = pad->GetEffectiveShape( layer );

                m_board->m_CopperItemRTreeCache->QueryCollidingPreparedCopper(
                        pad, padShape, layer,
                        // Filter:
                        [&]( BOARD_ITEM* other ) -> bool
                        {
                            if( !isOwn && !m_scope->Contains( other ) )
                                return false;

                            // Dedup on UUID, not heap address, so that exclusion
                            // checking against previously-generated violations will work
                            if( other->Type() == PCB_PAD_T && pad->m_Uuid > other->m_Uuid )
                            {
                                return false;
                            }

                            return true;
                        },
                        // Visitor
                        [&]( BOARD_ITEM* other, const std::shared_ptr<SHAPE>& aPreparedOther ) -> bool
                        {
                            const bool isPadOrVia = other->Type() == PCB_PAD_T || other->Type() == PCB_VIA_T;

                            testPadAgainstItem( pad, padShape, layer, other, aPreparedOther.get(),
                                                isPadOrVia ? &reported : nullptr );
                            return !m_drcEngine->IsCancelled();
                        },
                        m_board->m_DRCMaxClearance, true );

                collectZonesNear( pad, layer, zones );

                for( ZONE* zone : zones )
                {
                    if( !testsZone( isOwn, zone ) )
                        continue;

                    testItemAgainstZone( pad, zone, layer );

                    if( m_drcEngine->IsCancelled() )
                        return;
                }
            }
        }

        done.fetch_add( 1 );
    };

    size_t numFootprints = m_board->Footprints().size();
    auto   returns = tp.submit_loop( 0, numFootprints, fp_check, numFootprints, m_drcEngine->GetPoolPriority() );

    // Wait for all threads to finish
    for( const std::future<void>& ret : returns )
    {
        while( ret.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) ) != std::future_status::ready )
            reportProgress( done, numFootprints );
    }
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testGraphicClearances()
{
    thread_pool&        tp = m_drcEngine->GetThreadPool();
    size_t              count = m_board->Drawings().size();
    std::atomic<size_t> done( 1 );

    for( FOOTPRINT* footprint : m_board->Footprints() )
        count += footprint->GraphicalItems().size() + footprint->GetFields().size();

    REPORT_AUX( wxString::Format( wxT( "Testing %zu graphics..." ), count ) );

    auto isKnockoutText = []( BOARD_ITEM* item )
    {
        return ( item->Type() == PCB_TEXT_T || item->Type() == PCB_FIELD_T ) && item->IsKnockout();
    };

    auto testGraphicAgainstZone = [this, isKnockoutText]( BOARD_ITEM* item )
    {
        if( item->Type() == PCB_REFERENCE_IMAGE_T || isInvisibleText( item ) )
            return;

        if( !IsCopperLayer( item->GetLayer() ) )
            return;

        // Knockout text is most often knocked-out of a zone, so it's presumed to
        // collide with one.  However, if it collides with more than one, and they
        // have different nets, then we have a short.
        NETINFO_ITEM* inheritedNet = nullptr;

        PCB_LAYER_ID       layer = item->GetLayer();
        std::vector<ZONE*> zones;
        bool               isOwn = isScopeItem( item );
        bool               isKnockout = isKnockoutText( item );

        collectZonesNear( item, layer, zones );

        // Knockout text carries the net it takes from one zone to the next, so outside the
        // scope it is tested against all of them or, with no zone of the scope among them,
        // against none
        if( isKnockout && !isOwn
            && std::none_of( zones.begin(), zones.end(),
                             [&]( ZONE* zone )
                             {
                                 return testsZone( false, zone );
                             } ) )
        {
            return;
        }

        for( ZONE* zone : zones )
        {
            if( isKnockout )
                testKnockoutTextAgainstZone( item, &inheritedNet, zone );
            else if( testsZone( isOwn, zone ) )
                testItemAgainstZone( item, zone, layer );

            if( m_drcEngine->IsCancelled() )
                return;
        }
    };

    auto testCopperGraphic = [this]( BOARD_ITEM* graphic )
    {
        PCB_LAYER_ID           layer = graphic->GetLayer();
        std::shared_ptr<SHAPE> queryShape = graphic->GetEffectiveShape( layer );
        std::shared_ptr<SHAPE> semanticShape;
        bool                   isOwn = isScopeItem( graphic );

        m_board->m_CopperItemRTreeCache->QueryCollidingPreparedCopper(
                graphic, queryShape, layer,
                // Filter:
                [&]( BOARD_ITEM* other ) -> bool
                {
                    // Outside the scope a graphic looks only for the scope's items
                    if( !isOwn && !m_scope->Contains( other ) )
                        return false;

                    // Graphics are often compound shapes so ignore collisions between shapes
                    // in a single footprint.
                    if( graphic->Type() == PCB_SHAPE_T && other->Type() == PCB_SHAPE_T && graphic->GetParentFootprint()
                        && graphic->GetParentFootprint() == other->GetParentFootprint() )
                    {
                        return false;
                    }

                    // Track clearances are tested in testTrackClearances()
                    if( other->Type() == PCB_TRACE_T || other->Type() == PCB_ARC_T || other->Type() == PCB_VIA_T )
                    {
                        return false;
                    }

                    int graphicNet =
                            graphic->IsConnected() ? static_cast<BOARD_CONNECTED_ITEM*>( graphic )->GetNetCode() : 0;
                    int otherNet = other->IsConnected() ? effectiveNetCode( other, layer ) : 0;

                    if( graphicNet && graphicNet == otherNet )
                        return false;

                    // Dedup on UUID, not heap address, so that exclusion checking
                    // against previously-generated violations will work
                    if( ( other->Type() == PCB_SHAPE_T || other->Type() == PCB_TEXTBOX_T
                          || other->Type() == PCB_BARCODE_T )
                        && graphic->m_Uuid > other->m_Uuid )
                    {
                        return false;
                    }

                    return true;
                },
                // Visitor:
                [&]( BOARD_ITEM* other, const std::shared_ptr<SHAPE>& aPreparedOther ) -> bool
                {
                    if( !semanticShape )
                        semanticShape = graphic->GetEffectiveShape();

                    testSingleLayerItemAgainstItem( graphic, semanticShape.get(), layer, other, aPreparedOther.get() );

                    return !m_drcEngine->IsCancelled();
                },
                // A graphic's bbox inflates by width/2 where its shape inflates by
                // (width + 1)/2, and arc bounds differ again, so the credit is unsafe here
                m_board->m_DRCMaxClearance, false );
    };

    BS::multi_future<void> graphic_futures;

    // In a scoped run, only copper graphics that can reach the scope
    auto isTested = [this]( BOARD_ITEM* item ) -> bool
    {
        if( !m_scope )
            return true;

        if( !IsCopperLayer( item->GetLayer() ) && !item->IsOnCopperLayer() )
            return false;

        return canReachScope( item );
    };

    for( BOARD_ITEM* item : m_board->Drawings() )
    {
        m_drcEngine->PulseProgress();

        if( !isTested( item ) )
        {
            done.fetch_add( 1 );
            continue;
        }

        graphic_futures.push_back( tp.submit_task(
                [this, item, &done, testGraphicAgainstZone, testCopperGraphic]()
                {
                    if( !m_drcEngine->IsCancelled() )
                    {
                        testGraphicAgainstZone( item );

                        if( ( item->Type() == PCB_SHAPE_T || item->Type() == PCB_BARCODE_T )
                            && item->IsOnCopperLayer() )
                        {
                            testCopperGraphic( item );
                        }

                        done.fetch_add( 1 );
                    }
                },
                m_drcEngine->GetPoolPriority() ) );
    }

    for( FOOTPRINT* footprint : m_board->Footprints() )
    {
        m_drcEngine->PulseProgress();

        graphic_futures.push_back( tp.submit_task(
                [this, footprint, &done, testGraphicAgainstZone, testCopperGraphic, isTested]()
                {
                    for( BOARD_ITEM* item : footprint->GraphicalItems() )
                    {
                        if( !isTested( item ) )
                        {
                            done.fetch_add( 1 );
                            continue;
                        }

                        if( !m_drcEngine->IsCancelled() )
                        {
                            testGraphicAgainstZone( item );

                            if( ( item->Type() == PCB_SHAPE_T || item->Type() == PCB_BARCODE_T )
                                && item->IsOnCopperLayer() )
                            {
                                testCopperGraphic( item );
                            }

                            done.fetch_add( 1 );
                        }
                    }

                    // Fields (reference, value, etc.) live in their own list but render as real
                    // copper when placed on a copper layer, so they must be tested too.
                    for( PCB_FIELD* field : footprint->GetFields() )
                    {
                        if( !m_drcEngine->IsCancelled() && isTested( field ) )
                        {
                            testGraphicAgainstZone( field );
                            done.fetch_add( 1 );
                        }
                    }
                },
                m_drcEngine->GetPoolPriority() ) );
    }

    // Wait on our own futures, not the pool; the tasks hold done by reference until they return.
    // reportProgress() pumps the dialog and latches a Cancel click, so run it even when ready.
    for( std::future<void>& future : graphic_futures )
    {
        do
        {
            reportProgress( done, count );
        } while( future.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) )
                 != std::future_status::ready );
    }
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testTeardropClearances()
{
    LSET               boardCopperLayers = LSET::AllCuMask( m_board->GetCopperLayerCount() );
    std::vector<ZONE*> zones;

    for( ZONE* teardrop : m_board->m_DRCCopperZones )
    {
        if( !teardrop->IsTeardropArea() )
            continue;

        bool isOwn = isScopeItem( teardrop );

        for( PCB_LAYER_ID layer : LSET( teardrop->GetLayerSet() & boardCopperLayers ) )
        {
            if( m_drcEngine->IsCancelled() )
                return;

            collectZonesNear( teardrop, layer, zones );

            for( ZONE* zone : zones )
            {
                if( zone == teardrop )
                    continue;

                // Each teardrop-vs-teardrop pair is tested once, from the one with the lower id: ordering by
                // address made which of the two was reported first, and where, differ from one load to the next
                if( zone->IsTeardropArea() && zone->m_Uuid < teardrop->m_Uuid )
                    continue;

                if( !testsZone( isOwn, zone ) )
                    continue;

                testItemAgainstZone( teardrop, zone, layer );

                if( m_drcEngine->IsCancelled() )
                    return;
            }
        }
    }
}


/**
 * A vertex of an outline of @a aInner which lies in the copper of @a aOuter.  With no edge of one fill within the
 * clearance of an edge of the other, one vertex inside means the whole outline is inside.
 */
static std::optional<VECTOR2I> nestedOutlineVertex( const SHAPE_POLY_SET& aInner, const SHAPE_POLY_SET& aOuter,
                                                    const DRC_ENGINE& aEngine )
{
    for( int ii = 0; ii < aInner.OutlineCount(); ++ii )
    {
        if( aEngine.IsCancelled() )
            return std::nullopt;

        const SHAPE_LINE_CHAIN& inner = aInner.COutline( ii );

        // A stored fill can hold degenerate outlines with no copper
        if( inner.PointCount() < 3 )
            continue;

        for( int jj = 0; jj < aOuter.OutlineCount(); ++jj )
        {
            if( aOuter.COutline( jj ).BBox().Contains( inner.BBox() ) && aOuter.Contains( inner.CPoint( 0 ), jj ) )
                return inner.CPoint( 0 );
        }
    }

    return std::nullopt;
}


void DRC_TEST_PROVIDER_COPPER_CLEARANCE::testZonesToZones()
{
    using SEG_RTREE = KIRTREE::PACKED_RTREE<size_t, int, 2>;

    std::vector<std::map<PCB_LAYER_ID, std::vector<SEG>>> poly_segments( m_board->m_DRCCopperZones.size() );
    std::vector<std::map<PCB_LAYER_ID, SEG_RTREE>>        seg_rtrees( m_board->m_DRCCopperZones.size() );

    thread_pool&           tp = m_drcEngine->GetThreadPool();
    std::atomic<size_t>    done( 0 );
    size_t                 count = 0;
    BS::multi_future<void> zone_futures;

    auto reportZoneZoneViolation = [this]( ZONE* zoneA, ZONE* zoneB, const VECTOR2I& pt, const VECTOR2I& otherPt,
                                           int actual, const DRC_CONSTRAINT& constraint, PCB_LAYER_ID layer ) -> void
    {
        std::shared_ptr<DRC_ITEM> drcItem = DRC_ITEM::Create( DRCE_CLEARANCE );
        drcItem->SetErrorDetail( formatMsg( _( "(%s clearance %s; actual %s)" ), constraint.GetName(),
                                            constraint.GetValue().Min(), std::max( actual, 0 ) ) );
        drcItem->SetMeasurement( DRC_MEASUREMENT( constraint.GetValue().Min(), std::max( actual, 0 ) ) );
        drcItem->SetItems( zoneA, zoneB );
        drcItem->SetViolatingRule( constraint.GetParentRule() );
        reportTwoPointGeometry( drcItem, pt, pt, actual > 0 ? otherPt : pt, layer );
    };

    auto checkZones = [this, reportZoneZoneViolation, &poly_segments, &seg_rtrees,
                       &done]( size_t zoneA_idx, size_t zoneB_idx, PCB_LAYER_ID layer ) -> void
    {
        if( m_drcEngine->IsCancelled() )
        {
            done.fetch_add( 1 );
            return;
        }

        ZONE*          zoneA = m_board->m_DRCCopperZones[zoneA_idx];
        ZONE*          zoneB = m_board->m_DRCCopperZones[zoneB_idx];
        int            actual = 0;
        VECTOR2I       pt;
        VECTOR2I       otherPt;
        DRC_CONSTRAINT constraint = m_drcEngine->EvalRules( CLEARANCE_CONSTRAINT, zoneA, zoneB, layer );
        int            clearance = constraint.GetValue().Min();

        if( constraint.GetSeverity() != RPT_SEVERITY_IGNORE && clearance > 0 )
        {
            const auto refIt = poly_segments[zoneA_idx].find( layer );
            const auto targetIt = poly_segments[zoneB_idx].find( layer );
            const auto testIt = seg_rtrees[zoneB_idx].find( layer );

            if( refIt == poly_segments[zoneA_idx].end() || targetIt == poly_segments[zoneB_idx].end()
                || testIt == seg_rtrees[zoneB_idx].end() )
            {
                done.fetch_add( 1 );
                return;
            }

            const std::vector<SEG>& refSegments = refIt->second;
            const std::vector<SEG>& testSegments = targetIt->second;

            if( !testIt->second.empty() )
            {
                const SEG_RTREE& testTree = testIt->second;

                for( const SEG& refSegment : refSegments )
                {
                    // A single zone pair can be a long scan on a dense board.
                    if( m_drcEngine->IsCancelled() )
                    {
                        done.fetch_add( 1 );
                        return;
                    }

                    int  minX = std::min( refSegment.A.x, refSegment.B.x ) - clearance;
                    int  minY = std::min( refSegment.A.y, refSegment.B.y ) - clearance;
                    int  maxX = std::max( refSegment.A.x, refSegment.B.x ) + clearance;
                    int  maxY = std::max( refSegment.A.y, refSegment.B.y ) + clearance;
                    int  qmin[2] = { minX, minY };
                    int  qmax[2] = { maxX, maxY };
                    bool found = false;

                    auto visitor = [&]( size_t segIdx ) -> bool
                    {
                        const SEG& testSegment = testSegments[segIdx];
                        int64_t    dist_sq = 0;

                        refSegment.NearestPoints( testSegment, pt, otherPt, dist_sq );
                        actual = std::floor( std::sqrt( dist_sq ) + 0.5 );

                        if( actual < clearance )
                        {
                            found = true;
                            return false;
                        }

                        return true;
                    };

                    testTree.Search( qmin, qmax, visitor );

                    if( found )
                    {
                        done.fetch_add( 1 );
                        reportZoneZoneViolation( zoneA, zoneB, pt, otherPt, actual, constraint, layer );
                        return;
                    }
                }
            }

            // Edges clear of each other can still nest one fill inside the other
            const SHAPE_POLY_SET&   fillA = *zoneA->GetFill( layer );
            const SHAPE_POLY_SET&   fillB = *zoneB->GetFill( layer );
            std::optional<VECTOR2I> nested = nestedOutlineVertex( fillA, fillB, *m_drcEngine );

            if( !nested )
                nested = nestedOutlineVertex( fillB, fillA, *m_drcEngine );

            if( nested )
            {
                done.fetch_add( 1 );
                reportZoneZoneViolation( zoneA, zoneB, *nested, *nested, 0, constraint, layer );
                return;
            }
        }

        done.fetch_add( 1 );
    };

    // Pre-sort zones into layers
    std::map<PCB_LAYER_ID, std::vector<size_t>> zone_idx_by_layer;

    for( size_t ii = 0; ii < m_board->m_DRCCopperZones.size(); ii++ )
    {
        ZONE* zone = m_board->m_DRCCopperZones[ii];

        // Teardrop areas are tested as tracks, not zones
        if( zone->IsTeardropArea() )
            continue;

        for( PCB_LAYER_ID layer : zone->GetLayerSet() )
        {
            if( !IsCopperLayer( layer ) )
                continue;

            zone_idx_by_layer[layer].push_back( ii );
        }
    }

    struct ZONE_PAIR
    {
        size_t       first;
        size_t       second;
        PCB_LAYER_ID layer;
    };

    std::vector<ZONE_PAIR>                    candidates;
    std::set<std::pair<size_t, PCB_LAYER_ID>> participating;

    for( PCB_LAYER_ID layer : LAYER_RANGE( F_Cu, B_Cu, m_board->GetCopperLayerCount() ) )
    {
        if( !m_board->IsLayerEnabled( layer ) )
            continue;

        auto fillBox = [&]( size_t aIndex ) -> std::optional<BOX2I>
        {
            if( SHAPE_POLY_SET* poly = m_board->m_DRCCopperZones[aIndex]->GetFill( layer ) )
                return poly->BBoxFromCaches();

            return std::nullopt;
        };

        for( const auto& [ia, ia2] : CollectOverlappingPairs( zone_idx_by_layer[layer], fillBox ) )
        {
            ZONE* zoneA = m_board->m_DRCCopperZones[ia];
            ZONE* zoneB = m_board->m_DRCCopperZones[ia2];

            bool sameNet = zoneA->GetNetCode() == zoneB->GetNetCode() && zoneA->GetNetCode() >= 0;

            if( sameNet )
                continue;

            // rule areas may overlap at will
            if( zoneA->GetIsRuleArea() || zoneB->GetIsRuleArea() )
                continue;

            if( m_scope && !m_scope->Contains( zoneA ) && !m_scope->Contains( zoneB ) )
                continue;

            SHAPE_POLY_SET* polyA = zoneA->GetFill( layer );
            SHAPE_POLY_SET* polyB = zoneB->GetFill( layer );

            // Redundant with the enumeration above; retained as the parity boundary because a
            // future widening of this gate has to widen the enumeration by the same amount
            if( !polyA || !polyB || !polyA->BBoxFromCaches().Intersects( polyB->BBoxFromCaches() ) )
                continue;

            candidates.push_back( { ia, ia2, layer } );
            participating.emplace( ia, layer );
            participating.emplace( ia2, layer );
        }
    }

    for( const auto& [zoneIndex, layer] : participating )
    {
        SHAPE_POLY_SET* poly = m_board->m_DRCCopperZones[zoneIndex]->GetFill( layer );

        if( !poly )
            continue;

        std::vector<SEG>& segments = poly_segments[zoneIndex][layer];
        segments.reserve( poly->FullPointCount() );

        for( auto it = poly->IterateSegmentsWithHoles(); it; it++ )
        {
            SEG seg = *it;

            if( seg.A.x > seg.B.x )
                seg.Reverse();

            segments.push_back( seg );
        }

        SEG_RTREE::Builder builder;
        builder.Reserve( segments.size() );

        for( size_t si = 0; si < segments.size(); ++si )
        {
            const SEG& seg = segments[si];
            int        min[2] = { std::min( seg.A.x, seg.B.x ), std::min( seg.A.y, seg.B.y ) };
            int        max[2] = { std::max( seg.A.x, seg.B.x ), std::max( seg.A.y, seg.B.y ) };
            builder.Add( min, max, si );
        }

        seg_rtrees[zoneIndex].emplace( layer, builder.Build() );
    }

    count = candidates.size();

    for( const ZONE_PAIR& pair : candidates )
    {
        zone_futures.push_back( tp.submit_task(
                [checkZones, pair]()
                {
                    checkZones( pair.first, pair.second, pair.layer );
                },
                m_drcEngine->GetPoolPriority() ) );
    }

    // Wait on our own futures, not the pool; checkZones holds done and poly_segments by reference.
    // reportProgress() pumps the dialog and latches a Cancel click, so run it even when ready.
    for( std::future<void>& future : zone_futures )
    {
        do
        {
            reportProgress( done, count );
        } while( future.wait_for( std::chrono::milliseconds( DRC_PROGRESS_INTERVAL_MS ) )
                 != std::future_status::ready );
    }
}

namespace detail
{
static DRC_REGISTER_TEST_PROVIDER<DRC_TEST_PROVIDER_COPPER_CLEARANCE> dummy;
}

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

/**
 * @file test_pns_conflict_mode.cpp
 *
 * Shift+R's four conflict modes (#515, R1 of docs/reckless/interactive-routing.md): the cycle steps through Ignore,
 * Walk around, Shove and Stop and round again, the settings stored are each mode's, and a route in hand is laid again
 * on each press for the cursor where it is.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <utility>
#include <sstream>
#include <set>
#include <algorithm>
#include <array>
#include <map>
#include <vector>

#include <board.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <settings/settings_manager.h>

#include <router/pns_conflict_mode.h>
#include <router/pns_arc.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line_placer.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>


namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


/// The routing settings as each conflict mode stores them: the router mode, and whether violations are allowed
struct STORED
{
    PNS::PNS_MODE mode;
    bool          areViolationsAllowed;
};


STORED storedOf( const PNS::ROUTING_SETTINGS& aSettings )
{
    return { aSettings.Mode(), aSettings.GetAllowDRCViolationsSetting() };
}


/// A pad of net SIG to route from, and a track of net OTHER across the way the route goes
struct CONFLICT_MODE_FIXTURE
{
    CONFLICT_MODE_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( net );
        NETINFO_ITEM* other = new NETINFO_ITEM( &m_board, wxT( "OTHER" ), 2 );
        m_board.Add( other );

        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        m_board.Add( footprint );

        m_pad = new PAD( footprint );
        m_pad->SetAttribute( PAD_ATTRIB::SMD );
        m_pad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        m_pad->SetSize( F_Cu, VECTOR2I( mm( 2 ), mm( 2 ) ) );
        m_pad->SetLayerSet( PAD::SMDMask() );
        m_pad->SetNet( net );
        m_pad->SetPosition( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        footprint->Add( m_pad );

        FOOTPRINT* endFootprint = new FOOTPRINT( &m_board );
        endFootprint->SetPosition( VECTOR2I( mm( 35 ), mm( 10 ) ) );
        m_board.Add( endFootprint );

        m_endPad = new PAD( endFootprint );
        m_endPad->SetAttribute( PAD_ATTRIB::SMD );
        m_endPad->SetShape( F_Cu, PAD_SHAPE::RECTANGLE );
        m_endPad->SetSize( F_Cu, VECTOR2I( mm( 2 ), mm( 2 ) ) );
        m_endPad->SetLayerSet( PAD::SMDMask() );
        m_endPad->SetNet( net );
        m_endPad->SetPosition( VECTOR2I( mm( 35 ), mm( 10 ) ) );
        endFootprint->Add( m_endPad );
        m_net = net;
        m_other = other;

        // A differential pair's two pads, and another track of OTHER across its way
        for( int side = 0; side < 2; side++ )
        {
            NETINFO_ITEM* pairNet = new NETINFO_ITEM( &m_board, side ? wxT( "D_N" ) : wxT( "D_P" ), 3 + side );
            m_board.Add( pairNet );

            FOOTPRINT*     pairFootprint = new FOOTPRINT( &m_board );
            const VECTOR2I position( mm( 5 ), mm( 40 + 0.5 * side ) );
            pairFootprint->SetPosition( position );
            m_board.Add( pairFootprint );

            PAD* pad = new PAD( pairFootprint );
            pad->SetAttribute( PAD_ATTRIB::SMD );
            pad->SetShape( F_Cu, PAD_SHAPE::CIRCLE );
            pad->SetSize( F_Cu, VECTOR2I( mm( 0.3 ), mm( 0.3 ) ) );
            pad->SetLayerSet( PAD::SMDMask() );
            pad->SetNet( pairNet );
            pad->SetPosition( position );
            pairFootprint->Add( pad );
            m_pairPads.push_back( pad );
        }

        PCB_TRACK* across = new PCB_TRACK( &m_board );
        across->SetStart( VECTOR2I( mm( 20 ), mm( 36 ) ) );
        across->SetEnd( VECTOR2I( mm( 20 ), mm( 44 ) ) );
        across->SetWidth( mm( 0.25 ) );
        across->SetLayer( F_Cu );
        across->SetNet( other );
        m_board.Add( across );

        PCB_TRACK* track = new PCB_TRACK( &m_board );
        track->SetStart( m_otherStart );
        track->SetEnd( m_otherEnd );
        track->SetWidth( mm( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( other );
        m_board.Add( track );

        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
    }

    /// Start a route from the pad in @a aMode and lay it to the cursor, past the other net's track
    void routeTo( PNS::CONFLICT_MODE aMode, const VECTOR2I& aCursor )
    {
        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_pad );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        m_iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, m_pad->GetPosition() ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE(
                m_router.StartRouting( m_pad->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );
        m_router.Move( aCursor, nullptr );
    }

    /// Start a differential pair from its P pad in @a aMode and lay it to the cursor
    void routePairTo( PNS::CONFLICT_MODE aMode, const VECTOR2I& aCursor )
    {
        if( m_router.RoutingInProgress() )
            m_router.StopRouting();

        PNS::SetConflictMode( m_settings, aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();
        m_router.SetMode( PNS::PNS_MODE_ROUTE_DIFF_PAIR );

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_pairPads[0] );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetDiffPairWidth( mm( 0.2 ) );
        sizes.SetDiffPairGap( mm( 0.3 ) );
        sizes.SetTrackWidth( mm( 0.2 ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE_MESSAGE(
                m_router.StartRouting( m_pairPads[0]->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ),
                m_router.FailureReason() );
        m_router.Move( aCursor, nullptr );
    }

    /// Fix the route at each point in turn, the first with a via when @a aIsViaAtFirst
    void fixAt( const std::vector<VECTOR2I>& aPoints, bool aIsViaAtFirst )
    {
        for( size_t ii = 0; ii < aPoints.size(); ii++ )
        {
            if( ii == 0 && aIsViaAtFirst )
                m_router.ToggleViaPlacement();

            m_router.Move( aPoints[ii], nullptr );
            BOOST_REQUIRE( !m_router.FixRoute( aPoints[ii], nullptr, false, false ) );
            BOOST_REQUIRE( m_router.RoutingInProgress() );
        }
    }

    /// The tracks of a net in the router's world, end to end
    std::vector<SEG> copperOf( NETINFO_ITEM* aNet ) const
    {
        std::set<PNS::ITEM*> items;
        m_router.GetWorld()->AllItemsInNet( aNet, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );
        std::vector<SEG> copper;

        for( const PNS::ITEM* item : items )
        {
            if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
                copper.push_back( segment->Seg() );
            else if( const PNS::ARC* arc = dynamic_cast<const PNS::ARC*>( item ) )
                copper.push_back( SEG( arc->Anchor( 0 ), arc->Anchor( 1 ) ) );
        }

        return copper;
    }

    /// Whether the copper is one piece joined end to end that reaches each of the points
    static bool joins( const std::vector<SEG>& aCopper, const std::vector<VECTOR2I>& aPoints )
    {
        std::map<std::pair<long long, long long>, int> piece;

        auto key = []( const VECTOR2I& aPoint )
        {
            return std::make_pair( static_cast<long long>( aPoint.x ), static_cast<long long>( aPoint.y ) );
        };

        for( size_t ii = 0; ii < aCopper.size(); ii++ )
        {
            const int a = piece.count( key( aCopper[ii].A ) ) ? piece[key( aCopper[ii].A )] : -1;
            const int b = piece.count( key( aCopper[ii].B ) ) ? piece[key( aCopper[ii].B )] : -1;
            const int id = a >= 0 ? a : ( b >= 0 ? b : static_cast<int>( ii ) );

            for( auto& [point, label] : piece )
            {
                if( label == a || label == b )
                    label = id;
            }

            piece[key( aCopper[ii].A )] = id;
            piece[key( aCopper[ii].B )] = id;
        }

        std::set<int> pieces;

        for( const auto& [point, label] : piece )
            pieces.insert( label );

        for( const VECTOR2I& point : aPoints )
        {
            if( !piece.count( key( point ) ) )
                return false;
        }

        return pieces.size() == 1;
    }

    /// The points of the route's traces as it is laid now
    std::vector<VECTOR2I> routePoints()
    {
        std::vector<VECTOR2I> points;
        PNS::ITEM_SET         traces = m_router.Placer()->Traces();

        for( PNS::ITEM* item : traces.Items() )
        {
            if( const PNS::LINE* line = dynamic_cast<const PNS::LINE*>( item ) )
            {
                for( int ii = 0; ii < line->CLine().PointCount(); ii++ )
                    points.push_back( line->CLine().CPoint( ii ) );
            }
        }

        return points;
    }

    /// The route as it is laid now: the points of its traces, then the ends of the other net's tracks as the placer's
    /// node holds them (shoved or not), in order
    std::vector<VECTOR2I> laid()
    {
        std::vector<VECTOR2I> points;

        std::vector<std::array<long long, 4>> other;
        std::set<PNS::ITEM*>                  items;
        m_router.Placer()->CurrentNode()->AllItemsInNet( m_other, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );

        for( const PNS::ITEM* item : items )
        {
            if( const PNS::SEGMENT* segment = dynamic_cast<const PNS::SEGMENT*>( item ) )
                other.push_back( { segment->Seg().A.x, segment->Seg().A.y, segment->Seg().B.x, segment->Seg().B.y } );
        }

        std::sort( other.begin(), other.end() );

        PNS::ITEM_SET traces = m_router.Placer()->Traces();

        for( PNS::ITEM* item : traces.Items() )
        {
            if( const PNS::LINE* line = dynamic_cast<const PNS::LINE*>( item ) )
            {
                for( int ii = 0; ii < line->CLine().PointCount(); ii++ )
                    points.push_back( line->CLine().CPoint( ii ) );
            }
        }

        for( const std::array<long long, 4>& seg : other )
        {
            points.push_back( VECTOR2I( static_cast<int>( seg[0] ), static_cast<int>( seg[1] ) ) );
            points.push_back( VECTOR2I( static_cast<int>( seg[2] ), static_cast<int>( seg[3] ) ) );
        }

        return points;
    }

    SETTINGS_MANAGER      m_settingsManager;
    BOARD                 m_board;
    PAD*                  m_pad = nullptr;
    PAD*                  m_endPad = nullptr;
    std::vector<PAD*>     m_pairPads;
    NETINFO_ITEM*         m_net = nullptr;
    NETINFO_ITEM*         m_other = nullptr;
    const VECTOR2I        m_otherStart = VECTOR2I( mm( 20 ), mm( 6 ) );
    const VECTOR2I        m_otherEnd = VECTOR2I( mm( 20 ), mm( 14 ) );
    PNS_KICAD_IFACE_BASE  m_iface;
    PNS::ROUTING_SETTINGS m_settings;
    PNS::ROUTER           m_router;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( PnsConflictMode, CONFLICT_MODE_FIXTURE )


BOOST_AUTO_TEST_CASE( TheCycleStepsIgnoreWalkAroundShoveStopAndRoundAgain )
{
    using M = PNS::CONFLICT_MODE;

    const std::vector<M> order = { M::IGNORE_OBSTACLES, M::WALK_AROUND, M::SHOVE, M::STOP };

    BOOST_REQUIRE_EQUAL( PNS::CONFLICT_MODE_CYCLE.size(), order.size() );

    for( size_t ii = 0; ii < order.size(); ii++ )
    {
        BOOST_CHECK( PNS::CONFLICT_MODE_CYCLE[ii] == order[ii] );
        BOOST_CHECK( PNS::NextConflictMode( order[ii] ) == order[( ii + 1 ) % order.size()] );
    }

    // Four presses from any mode come back to it
    for( M start : order )
    {
        M mode = start;

        for( int press = 0; press < 4; press++ )
            mode = PNS::NextConflictMode( mode );

        BOOST_CHECK( mode == start );
    }
}


BOOST_AUTO_TEST_CASE( EachModeIsStoredAsItsRouterModeAndViolationFlag )
{
    using M = PNS::CONFLICT_MODE;

    PNS::SetConflictMode( m_settings, M::IGNORE_OBSTACLES );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_MarkObstacles );
    BOOST_CHECK( storedOf( m_settings ).areViolationsAllowed );
    BOOST_CHECK( m_settings.AllowDRCViolations() );

    PNS::SetConflictMode( m_settings, M::STOP );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_MarkObstacles );
    BOOST_CHECK( !storedOf( m_settings ).areViolationsAllowed );

    PNS::SetConflictMode( m_settings, M::WALK_AROUND );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_Walkaround );
    BOOST_CHECK( !m_settings.AllowDRCViolations() );

    PNS::SetConflictMode( m_settings, M::SHOVE );
    BOOST_CHECK( storedOf( m_settings ).mode == PNS::RM_Shove );

    // Each reads back as itself
    for( M mode : PNS::CONFLICT_MODE_CYCLE )
    {
        PNS::SetConflictMode( m_settings, mode );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );
    }
}


BOOST_AUTO_TEST_CASE( AFreshRouterStartsInShove )
{
    PNS::ROUTING_SETTINGS fresh( nullptr, "" );
    BOOST_CHECK( PNS::ConflictModeOf( fresh ) == PNS::CONFLICT_MODE::SHOVE );
}


/**
 * A route in hand is laid again on each press, for the cursor where it is: after each press it is laid as a route
 * started in that mode and moved to the same cursor is.
 */
BOOST_AUTO_TEST_CASE( EachPressLaysTheRouteInHandAgainWhereTheCursorIs )
{
    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );

    // How a route to the cursor is laid in each mode
    std::vector<std::vector<VECTOR2I>> expected;

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        routeTo( mode, cursor );
        expected.push_back( laid() );
    }

    // The modes lay it differently here, or the test would prove nothing: around the track, through it, or shoving it
    BOOST_REQUIRE( expected[1] != expected[2] );
    BOOST_REQUIRE( expected[1] != expected[3] );

    // Start in Stop, the last, and press twice round the cycle with the cursor still
    routeTo( PNS::CONFLICT_MODE::STOP, cursor );

    for( size_t press = 0; press < 2 * PNS::CONFLICT_MODE_CYCLE.size(); press++ )
    {
        const PNS::CONFLICT_MODE mode = PNS::CycleConflictMode( m_router, cursor, nullptr );

        BOOST_CHECK( mode == PNS::CONFLICT_MODE_CYCLE[press % PNS::CONFLICT_MODE_CYCLE.size()] );
        BOOST_CHECK( PNS::ConflictModeOf( m_settings ) == mode );

        BOOST_TEST_CONTEXT( "press " << press + 1 )
        {
            BOOST_CHECK( laid() == expected[press % PNS::CONFLICT_MODE_CYCLE.size()] );
        }
    }
}


BOOST_AUTO_TEST_CASE( APressKeepsWhatTheRouteHasFixed )
{
    // Walk around, with the first stretch fixed by a click short of the other net's track
    routeTo( PNS::CONFLICT_MODE::WALK_AROUND, VECTOR2I( mm( 12 ), mm( 10 ) ) );
    const VECTOR2I fixed( mm( 12 ), mm( 10 ) );
    m_router.FixRoute( fixed, nullptr, false, false );
    BOOST_REQUIRE( m_router.RoutingInProgress() );

    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );
    m_router.Move( cursor, nullptr );

    // Each press lays again only what follows the fixed point
    for( size_t press = 0; press < PNS::CONFLICT_MODE_CYCLE.size(); press++ )
    {
        PNS::CycleConflictMode( m_router, cursor, nullptr );

        const std::vector<VECTOR2I> points = routePoints();
        BOOST_REQUIRE( !points.empty() );
        BOOST_CHECK( points.front() == fixed );
        BOOST_CHECK( points.back() == cursor );
    }
}


/**
 * After a click, which fixes the route so far, each press lays the unfixed part exactly as a route fixed at the same
 * point and then moved in that mode is: after one click, after a click that ends in a via, and after two clicks.
 */
BOOST_AUTO_TEST_CASE( AfterAClickEachPressLaysTheUnfixedPartAsARouteFixedThereAndMovedInThatMode )
{
    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );

    const struct
    {
        const char*           name;
        std::vector<VECTOR2I> clicks;
        bool                  isViaAtFirst;
    } cases[] = { { "one click", { VECTOR2I( mm( 12 ), mm( 10 ) ) }, false },
                  { "a click ending in a via", { VECTOR2I( mm( 12 ), mm( 10 ) ) }, true },
                  { "two clicks", { VECTOR2I( mm( 9 ), mm( 10 ) ), VECTOR2I( mm( 12 ), mm( 10 ) ) }, false } };

    for( const auto& clickCase : cases )
    {
        BOOST_TEST_CONTEXT( clickCase.name )
        {
            // Fixed in Stop, then moved in each mode
            std::vector<std::vector<VECTOR2I>> expected;

            for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
            {
                routeTo( PNS::CONFLICT_MODE::STOP, clickCase.clicks.front() );
                fixAt( clickCase.clicks, clickCase.isViaAtFirst );
                PNS::SetConflictMode( m_settings, mode );
                m_router.Move( cursor, nullptr );
                expected.push_back( laid() );
            }

            // Fixed in Stop, moved in Stop, then pressed round the cycle with the cursor still
            routeTo( PNS::CONFLICT_MODE::STOP, clickCase.clicks.front() );
            fixAt( clickCase.clicks, clickCase.isViaAtFirst );
            m_router.Move( cursor, nullptr );

            for( size_t press = 0; press < 2 * PNS::CONFLICT_MODE_CYCLE.size(); press++ )
            {
                PNS::CycleConflictMode( m_router, cursor, nullptr );

                BOOST_TEST_CONTEXT( "press " << press + 1 )
                {
                    BOOST_CHECK( laid() == expected[press % PNS::CONFLICT_MODE_CYCLE.size()] );
                }
            }

            m_router.StopRouting();
        }
    }
}


/**
 * A route whose first part was fixed in one mode and which is finished in another, for every pair of the four, with
 * and without a Backspace after the switch: what is committed is the whole route joined from pad to pad, with no track
 * doubled, the other net's track whole, and no collision unless Ignore obstacles laid part of it; or nothing is
 * committed and the board is as it was.
 */
BOOST_AUTO_TEST_CASE( ARouteFinishedInAnotherModeCommitsWholeCopper )
{
    const VECTOR2I past( mm( 25 ), mm( 10 ) );
    const VECTOR2I cursor( mm( 28 ), mm( 10 ) );

    std::ostringstream summary;

    for( PNS::CONFLICT_MODE first : PNS::CONFLICT_MODE_CYCLE )
    {
        for( PNS::CONFLICT_MODE then : PNS::CONFLICT_MODE_CYCLE )
        {
            for( bool isBackspaced : { false, true } )
            {
                routeTo( first, past );
                m_router.FixRoute( past, nullptr, false, false );
                const bool isFixed = m_router.RoutingInProgress() && m_router.Placer()->HasPlacedAnything();

                m_router.Move( cursor, nullptr );

                // Shift+R until the mode is the one to finish in
                for( int press = 0; press < 4 && PNS::ConflictModeOf( m_settings ) != then; press++ )
                    PNS::CycleConflictMode( m_router, cursor, nullptr );

                if( isBackspaced && isFixed )
                    m_router.UndoLastSegment();

                PNS::ITEM* end = m_router.GetWorld()->FindItemByParent( m_endPad );
                m_router.Move( m_endPad->GetPosition(), end );
                // A click the mode refuses puts nothing down, and Esc leaves the board as it was, as in the tool
                if( m_router.FixRoute( m_endPad->GetPosition(), end, true, false ) && m_router.RoutingInProgress() )
                    m_router.CommitRouting();

                if( m_router.RoutingInProgress() )
                    m_router.StopRouting();

                const std::vector<SEG> signal = copperOf( m_net );
                // The track of OTHER this route meets (the other one lies across the pair's way, far below)
                std::vector<SEG> other;

                for( const SEG& seg : copperOf( m_other ) )
                {
                    if( seg.A.y < mm( 30 ) && seg.B.y < mm( 30 ) )
                        other.push_back( seg );
                }
                const bool isCommitted = !signal.empty();

                std::set<std::array<long long, 4>> unique;
                bool                               isDoubled = false;

                // A track the same either way round, by its coordinates (VECTOR2's own order is by length)
                for( const SEG& seg : signal )
                {
                    std::array<long long, 4> key = { seg.A.x, seg.A.y, seg.B.x, seg.B.y };

                    if( std::make_pair( seg.B.x, seg.B.y ) < std::make_pair( seg.A.x, seg.A.y ) )
                        key = { seg.B.x, seg.B.y, seg.A.x, seg.A.y };

                    isDoubled |= !unique.insert( key ).second;
                }

                bool                 isColliding = false;
                std::set<PNS::ITEM*> items;
                m_router.GetWorld()->AllItemsInNet( m_net, items, PNS::ITEM::SEGMENT_T | PNS::ITEM::ARC_T );

                for( PNS::ITEM* item : items )
                    isColliding |= m_router.GetWorld()->CheckColliding( item ).has_value();

                const bool isIgnoring =
                        first == PNS::CONFLICT_MODE::IGNORE_OBSTACLES || then == PNS::CONFLICT_MODE::IGNORE_OBSTACLES;

                summary << static_cast<int>( first ) << "->" << static_cast<int>( then )
                        << ( isBackspaced ? " backspaced" : "" ) << ": fixed " << isFixed << ", committed "
                        << isCommitted << ", collides " << isColliding << "\n";

                BOOST_TEST_CONTEXT( "first " << static_cast<int>( first ) << ", then " << static_cast<int>( then )
                                             << ( isBackspaced ? ", backspaced" : "" ) )
                {
                    if( isCommitted )
                    {
                        BOOST_CHECK( joins( signal, { m_pad->GetPosition(), m_endPad->GetPosition() } ) );
                        BOOST_CHECK( !isDoubled );
                        BOOST_CHECK( isIgnoring || !isColliding );
                    }

                    // The other net's track, shoved or not, is one piece
                    BOOST_CHECK( !other.empty() && joins( other, {} ) );

                    // and where nothing that shoves it is left (its shoving part taken back, the rest laid without
                    // shoving), it is back where it was
                    if( ( isBackspaced || first != PNS::CONFLICT_MODE::SHOVE ) && then != PNS::CONFLICT_MODE::SHOVE )
                    {
                        BOOST_CHECK( other.size() == 1
                                     && ( ( other[0].A == m_otherStart && other[0].B == m_otherEnd )
                                          || ( other[0].A == m_otherEnd && other[0].B == m_otherStart ) ) );
                    }
                }
            }
        }
    }

    BOOST_TEST_MESSAGE( summary.str() );
}


/**
 * A differential pair in hand is laid again on each press too: the pair and the other net's copper are as for a pair
 * started in that mode and moved to the same cursor. The pair placer keeps no tail, but in Shove it lays on the shove's
 * node, so a press out of Shove must not leave its neighbors pushed aside.
 */
BOOST_AUTO_TEST_CASE( EachPressLaysAPairInHandAgainWhereTheCursorIs )
{
    const VECTOR2I cursor( mm( 30 ), mm( 40.25 ) );

    std::vector<std::vector<VECTOR2I>> expected;

    for( PNS::CONFLICT_MODE mode : PNS::CONFLICT_MODE_CYCLE )
    {
        routePairTo( mode, cursor );
        expected.push_back( laid() );
    }

    // Walking around the track and shoving it lay the pair differently, or the test would prove nothing
    BOOST_REQUIRE( expected[1] != expected[2] );

    // Twice round the cycle, from Stop, with the cursor still
    routePairTo( PNS::CONFLICT_MODE::STOP, cursor );

    for( size_t press = 0; press < 2 * PNS::CONFLICT_MODE_CYCLE.size(); press++ )
    {
        PNS::CycleConflictMode( m_router, cursor, nullptr );

        BOOST_TEST_CONTEXT( "press " << press + 1 )
        {
            BOOST_CHECK( laid() == expected[press % PNS::CONFLICT_MODE_CYCLE.size()] );
        }
    }

    m_router.StopRouting();
    m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
}


/**
 * A press's request to lay the route again survives a move whose step is taken back (an anytime move out of time): the
 * next move still lays it from the fixed node in the new mode, not from the node a shove left.
 */
BOOST_AUTO_TEST_CASE( APressSurvivesAStepTakenBack )
{
    const VECTOR2I cursor( mm( 30 ), mm( 10 ) );

    routeTo( PNS::CONFLICT_MODE::STOP, cursor );
    const std::vector<VECTOR2I> expected = laid();

    // Laid in Shove, the neighbor pushed aside; then Stop, and the press's move taken back
    routeTo( PNS::CONFLICT_MODE::SHOVE, cursor );
    BOOST_REQUIRE( laid() != expected );

    PNS::SetConflictMode( m_settings, PNS::CONFLICT_MODE::STOP );

    PNS::LINE_PLACER* placer = dynamic_cast<PNS::LINE_PLACER*>( m_router.Placer() );
    BOOST_REQUIRE( placer );

    placer->ForgetUnfixedPart();
    placer->BeginStep();
    placer->Move( cursor, nullptr );
    placer->RollbackStep();

    // The next move, in a step of its own, lays it as a route laid in Stop
    placer->Move( cursor, nullptr );
    BOOST_CHECK( laid() == expected );
}


BOOST_AUTO_TEST_CASE( APressWithNoRouteInHandOnlyStoresTheMode )
{
    PNS::SetConflictMode( m_settings, PNS::CONFLICT_MODE::SHOVE );
    BOOST_CHECK( !m_router.RoutingInProgress() );
    BOOST_CHECK( PNS::CycleConflictMode( m_router, VECTOR2I( mm( 30 ), mm( 10 ) ), nullptr )
                 == PNS::CONFLICT_MODE::STOP );
    BOOST_CHECK( !m_router.RoutingInProgress() );
}


BOOST_AUTO_TEST_SUITE_END()

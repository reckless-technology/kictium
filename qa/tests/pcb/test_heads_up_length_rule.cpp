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
 * @file
 * The routing line's length against its rule (#519): judged as DRC judges, each side of each limit and at it, and
 * measured as DRC will measure the net once the route in hand is committed.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <memory>
#include <vector>

#include <board.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <length_delay_calculation/length_delay_calculation.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <router/pns_item.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_node.h>
#include <router/pns_placement_algo.h>
#include <router/pns_router.h>
#include <router/pns_routing_settings.h>
#include <router/pns_segment.h>
#include <router/pns_sizes_settings.h>
#include <router/pns_solid.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_heads_up_model.h>

namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


MINOPTMAX<int> limits( int aMinimum, int aTarget, int aMaximum )
{
    MINOPTMAX<int> value;
    value.SetMin( aMinimum );
    value.SetOpt( aTarget );
    value.SetMax( aMaximum );
    return value;
}


/// The router's interface, writing what a route commits straight into the board, as the editor's commit would
class BOARD_WRITING_IFACE : public PNS_KICAD_IFACE
{
public:
    void AddItem( PNS::ITEM* aItem ) override
    {
        if( BOARD_CONNECTED_ITEM* boardItem = createBoardItem( aItem ) )
        {
            GetBoard()->Add( boardItem );
            aItem->SetParent( boardItem );
        }
    }

    void RemoveItem( PNS::ITEM* aItem ) override
    {
        if( BOARD_ITEM* parent = aItem->Parent() )
        {
            GetBoard()->Remove( parent );
            m_removed.emplace_back( parent );
        }
    }

    /// A changed segment changes its board track in place, as the editor's interface does
    void UpdateItem( PNS::ITEM* aItem ) override
    {
        PCB_TRACK* track = dynamic_cast<PCB_TRACK*>( aItem->Parent() );

        BOOST_REQUIRE( track && aItem->Kind() == PNS::ITEM::SEGMENT_T );

        const SEG& segment = static_cast<PNS::SEGMENT*>( aItem )->Seg();
        track->SetStart( segment.A );
        track->SetEnd( segment.B );
    }

    void Commit() override {}

    // No view: nothing is drawn
    void EraseView() override {}
    bool IsAnyLayerVisible( const PNS_LAYER_RANGE& aLayer [[maybe_unused]] ) const override { return true; }
    bool IsItemVisible( const PNS::ITEM* aItem [[maybe_unused]] ) const override { return true; }
    void HideItem( PNS::ITEM* aItem [[maybe_unused]] ) override {}

    void DisplayItem( const PNS::ITEM* aItem [[maybe_unused]], int aClearance [[maybe_unused]],
                      bool aEdit [[maybe_unused]] = false, int aFlags [[maybe_unused]] = 0 ) override
    {
    }

    void DisplayPathLine( const SHAPE_LINE_CHAIN& aLine [[maybe_unused]], int aImportance [[maybe_unused]] ) override {}

    void DisplayRatline( const SHAPE_LINE_CHAIN& aRatline [[maybe_unused]],
                         PNS::NET_HANDLE         aNet [[maybe_unused]] ) override
    {
    }

    void      UpdateNet( PNS::NET_HANDLE aNet [[maybe_unused]] ) override {}
    EDA_UNITS GetUnits() const override { return EDA_UNITS::MM; }

private:
    std::vector<std::unique_ptr<BOARD_ITEM>> m_removed;
};


struct LENGTH_RULE_FIXTURE
{
    LENGTH_RULE_FIXTURE() :
            m_settings( nullptr, "" )
    {
        m_board.SetCopperLayerCount( 2 );

        // A via's height counts in its net's length
        m_board.GetDesignSettings().m_UseHeightForLengthCalcs = true;

        m_net = new NETINFO_ITEM( &m_board, wxT( "SIG" ), 1 );
        m_board.Add( m_net );

        m_start = addPad( m_net, VECTOR2I( mm( 5 ), mm( 10 ) ), false );
        m_end = addPad( m_net, VECTOR2I( mm( 35 ), mm( 10 ) ), false );

        for( int side = 0; side < 2; side++ )
        {
            NETINFO_ITEM* pairNet = new NETINFO_ITEM( &m_board, side ? wxT( "D_N" ) : wxT( "D_P" ), 2 + side );
            m_board.Add( pairNet );
            m_pairNets.push_back( pairNet );
            m_pairStarts.push_back( addPad( pairNet, VECTOR2I( mm( 5 ), mm( 40 + 0.5 * side ) ), true ) );
            m_pairEnds.push_back( addPad( pairNet, VECTOR2I( mm( 25 ), mm( 40 + 0.5 * side ) ), true ) );
        }
    }

    PAD* addPad( NETINFO_ITEM* aNet, const VECTOR2I& aPosition, bool aIsSmall )
    {
        FOOTPRINT* footprint = new FOOTPRINT( &m_board );
        footprint->SetPosition( aPosition );
        m_board.Add( footprint );

        PAD* pad = new PAD( footprint );
        pad->SetAttribute( PAD_ATTRIB::SMD );
        pad->SetShape( F_Cu, aIsSmall ? PAD_SHAPE::CIRCLE : PAD_SHAPE::RECTANGLE );
        pad->SetSize( F_Cu, aIsSmall ? VECTOR2I( mm( 0.3 ), mm( 0.3 ) ) : VECTOR2I( mm( 2 ), mm( 2 ) ) );
        pad->SetLayerSet( PAD::SMDMask() );
        pad->SetNet( aNet );
        pad->SetPosition( aPosition );
        footprint->Add( pad );
        return pad;
    }

    void addTrack( const VECTOR2I& aStart, const VECTOR2I& aEnd, NETINFO_ITEM* aNet )
    {
        PCB_TRACK* track = new PCB_TRACK( &m_board );
        track->SetStart( aStart );
        track->SetEnd( aEnd );
        track->SetWidth( mm( 0.25 ) );
        track->SetLayer( F_Cu );
        track->SetNet( aNet );
        m_board.Add( track );
    }

    /// The net's items on the board, as the routing tool finds them once per net
    std::vector<BOARD_CONNECTED_ITEM*> itemsOf( const NETINFO_ITEM* aNet )
    {
        std::vector<BOARD_CONNECTED_ITEM*> items;

        for( PCB_TRACK* track : m_board.Tracks() )
        {
            if( track->GetNet() == aNet )
                items.push_back( track );
        }

        for( FOOTPRINT* footprint : m_board.Footprints() )
        {
            for( PAD* pad : footprint->Pads() )
            {
                if( pad->GetNet() == aNet )
                    items.push_back( pad );
            }
        }

        return items;
    }

    /// The net as DRC's length check measures it on the board
    LENGTH_DELAY_STATS drcMeasure( const NETINFO_ITEM* aNet )
    {
        std::vector<LENGTH_DELAY_CALCULATION_ITEM> items;

        // DRC builds the connectivity first, from which a via's span is taken
        m_board.BuildConnectivity();

        for( BOARD_CONNECTED_ITEM* item : itemsOf( aNet ) )
            items.push_back( m_board.GetLengthCalculation()->GetLengthCalculationItem( item ) );

        return m_board.GetLengthCalculation()->CalculateNetLength( items );
    }

    void startRoute( PAD* aStart, PNS::ROUTER_MODE aMode )
    {
        m_iface.SetBoard( &m_board );
        m_router.SetInterface( &m_iface );
        m_router.LoadSettings( &m_settings );
        m_router.SetMode( aMode );
        m_router.ClearWorld();
        m_router.SyncWorld();

        PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( aStart );
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetDiffPairWidth( mm( 0.2 ) );
        sizes.SetDiffPairGap( mm( 0.3 ) );
        m_iface.SetStartLayerFromPCBNew( F_Cu );
        BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, aStart->GetPosition() ) );
        m_router.UpdateSizes( sizes );
        BOOST_REQUIRE(
                m_router.StartRouting( aStart->GetPosition(), start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );
    }

    /// Place a via at \a aPoint taking the route from \a aFrom to \a aTo, as the routing tool does
    void placeVia( const VECTOR2I& aPoint, PCB_LAYER_ID aFrom, PCB_LAYER_ID aTo )
    {
        PNS::SIZES_SETTINGS sizes( m_router.Sizes() );
        sizes.SetViaDiameter( mm( 0.6 ) );
        sizes.SetViaDrill( mm( 0.3 ) );
        sizes.SetViaType( VIATYPE::THROUGH );
        sizes.ClearLayerPairs();
        sizes.AddLayerPair( m_iface.GetPNSLayerFromBoardLayer( aFrom ), m_iface.GetPNSLayerFromBoardLayer( aTo ) );
        m_router.UpdateSizes( sizes );

        if( !m_router.IsPlacingVia() )
            m_router.ToggleViaPlacement();

        BOOST_REQUIRE( m_router.Move( aPoint, nullptr ) );
        BOOST_REQUIRE( m_router.IsPlacingVia() );
        m_router.FixRoute( aPoint, nullptr, false, false );

        // and the tool then takes the route on to the via's other layer
        m_router.SwitchLayer( m_iface.GetPNSLayerFromBoardLayer( aTo ) );
        BOOST_REQUIRE_EQUAL( m_router.GetCurrentLayer(), m_iface.GetPNSLayerFromBoardLayer( aTo ) );
    }

    /// The routing line's measure of a net now, with the route in hand
    LENGTH_DELAY_STATS lineMeasure( const std::vector<BOARD_CONNECTED_ITEM*>& aItems, NETINFO_ITEM* aNet )
    {
        return m_iface.MeasureNetWithRoute( aItems, m_router.Placer()->CurrentNode(), m_router.Placer()->Traces(),
                                            aNet );
    }

    /// Lay the route to the end pad and finish it there, which commits it
    void finishAt( PAD* aEnd )
    {
        PNS::ITEM* end = m_router.GetWorld()->FindItemByParent( aEnd );
        m_router.FixRoute( aEnd->GetPosition(), end, true, false );

        if( m_router.RoutingInProgress() )
            m_router.CommitRouting();
    }

    SETTINGS_MANAGER           m_settingsManager;
    BOARD                      m_board;
    PNS::ROUTING_SETTINGS      m_settings;
    BOARD_WRITING_IFACE        m_iface;
    PNS::ROUTER                m_router;
    NETINFO_ITEM*              m_net = nullptr;
    PAD*                       m_start = nullptr;
    PAD*                       m_end = nullptr;
    std::vector<NETINFO_ITEM*> m_pairNets;
    std::vector<PAD*>          m_pairStarts;
    std::vector<PAD*>          m_pairEnds;
};
} // namespace


BOOST_AUTO_TEST_SUITE( HeadsUpLengthJudgment )


BOOST_AUTO_TEST_CASE( EachSideOfEachLimitAndAtItIsJudgedAsDrcJudges )
{
    const MINOPTMAX<int> rule = limits( mm( 40 ), mm( 45 ), mm( 50 ) );

    const struct
    {
        int             routed;
        LENGTH_JUDGMENT expected;
    } cases[] = { { mm( 40 ) - 1, LENGTH_JUDGMENT::SHORT },    { mm( 40 ), LENGTH_JUDGMENT::IN_RANGE },
                  { mm( 40 ) + 1, LENGTH_JUDGMENT::IN_RANGE }, { mm( 50 ) - 1, LENGTH_JUDGMENT::IN_RANGE },
                  { mm( 50 ), LENGTH_JUDGMENT::IN_RANGE },     { mm( 50 ) + 1, LENGTH_JUDGMENT::LONG } };

    for( const auto& entry : cases )
    {
        // At the pad, so judged on what is routed
        const HEADS_UP_LENGTH_RULE judged = HeadsUpLengthRule( rule, false, entry.routed, std::nullopt );

        BOOST_TEST_INFO( "routed " << entry.routed );
        BOOST_CHECK( judged.isJudgedOnRouted );
        BOOST_CHECK( judged.judgment == entry.expected );
        BOOST_CHECK( judged.judgment == JudgeLength( rule, entry.routed ) );
        BOOST_CHECK_EQUAL( *judged.limits.minimum, mm( 40 ) );
        BOOST_CHECK_EQUAL( *judged.limits.target, mm( 45 ) );
        BOOST_CHECK_EQUAL( *judged.limits.maximum, mm( 50 ) );

        // Short of the pad, the same total as an estimate is judged the same way
        const HEADS_UP_LENGTH_RULE estimated =
                HeadsUpLengthRule( rule, false, entry.routed - mm( 5 ), static_cast<long long>( mm( 5 ) ) );

        BOOST_CHECK( !estimated.isJudgedOnRouted );
        BOOST_CHECK_EQUAL( estimated.estimated, entry.routed );
        BOOST_CHECK( estimated.judgment == entry.expected );
    }
}


BOOST_AUTO_TEST_CASE( ARuleWithOnlyOneLimitJudgesOnlyByIt )
{
    MINOPTMAX<int> atMost;
    atMost.SetMax( mm( 10 ) );

    BOOST_CHECK( HeadsUpLengthRule( atMost, false, 0, std::nullopt ).judgment == LENGTH_JUDGMENT::IN_RANGE );
    BOOST_CHECK( HeadsUpLengthRule( atMost, false, mm( 10 ) + 1, std::nullopt ).judgment == LENGTH_JUDGMENT::LONG );
    BOOST_CHECK( !HeadsUpLengthRule( atMost, false, 0, std::nullopt ).limits.minimum );
}


BOOST_AUTO_TEST_CASE( APairsSkewIsTheShorterLessTheLongerJudgedAsDrcJudges )
{
    MINOPTMAX<int> skewRule;
    skewRule.SetMin( mm( 0.05 ) );
    skewRule.SetMax( mm( 0.1 ) );

    const struct
    {
        int           difference;
        SKEW_JUDGMENT expected;
    } cases[] = { { 0, SKEW_JUDGMENT::TOO_SMALL },
                  { mm( 0.05 ) - 1, SKEW_JUDGMENT::TOO_SMALL },
                  { mm( 0.05 ), SKEW_JUDGMENT::IN_RANGE },
                  { mm( 0.1 ), SKEW_JUDGMENT::IN_RANGE },
                  { mm( 0.1 ) + 1, SKEW_JUDGMENT::TOO_LARGE } };

    for( const auto& entry : cases )
    {
        for( int longer = 0; longer < 2; longer++ )
        {
            const long long          base = mm( 20 );
            const long long          positive = longer ? base + entry.difference : base;
            const long long          negative = longer ? base : base + entry.difference;
            const HEADS_UP_PAIR_SKEW pair = HeadsUpPairSkew( positive, negative, false, skewRule );

            BOOST_TEST_INFO( "difference " << entry.difference << ", positive longer " << longer );
            BOOST_CHECK_EQUAL( pair.skew, -entry.difference );
            BOOST_CHECK( pair.judgment == entry.expected );
            BOOST_CHECK( pair.judgment
                         == JudgeSkew( skewRule,
                                       SkewAgainstLongest( static_cast<double>( std::min( positive, negative ) ),
                                                           static_cast<double>( std::max( positive, negative ) ) ),
                                       false ) );
        }
    }

    BOOST_CHECK( !HeadsUpPairSkew( mm( 1 ), mm( 2 ), false, std::nullopt ).limits );
}


BOOST_AUTO_TEST_CASE( TheLineSaysTheLimitsTheVerdictAndWhatItJudged )
{
    HEADS_UP_ROUTE route;
    route.netName = wxT( "SIG" );
    route.netLength = mm( 30 );
    route.lengthRule = HeadsUpLengthRule( limits( mm( 40 ), mm( 45 ), mm( 50 ) ), false, mm( 30 ), mm( 25 ) );

    wxString text = BuildHeadsUpRouteLines( route, EDA_UNITS::MM ).back();

    BOOST_TEST_MESSAGE( text );
    BOOST_CHECK( text.Contains( wxT( "Estimated 55" ) ) );
    BOOST_CHECK( text.Contains( wxT( "[Min 40" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Target 45" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Max 50" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Long, as estimated" ) ) );

    route.lengthRule = HeadsUpLengthRule( limits( mm( 40 ), mm( 45 ), mm( 50 ) ), false, mm( 30 ), std::nullopt );
    text = BuildHeadsUpRouteLines( route, EDA_UNITS::MM ).back();

    BOOST_CHECK( !text.Contains( wxT( "Estimated" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Short, as routed" ) ) );

    // A pair: both members and the skew, against the skew rule
    MINOPTMAX<int> skewRule;
    skewRule.SetMax( mm( 0.1 ) );
    route.lengthRule.reset();
    route.pairSkew = HeadsUpPairSkew( mm( 20 ), mm( 20.5 ), false, skewRule );
    text = BuildHeadsUpRouteLines( route, EDA_UNITS::MM ).back();

    BOOST_TEST_MESSAGE( text );
    BOOST_CHECK( text.Contains( wxT( "Pair 20" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Skew -0.5" ) ) );
    BOOST_CHECK( text.Contains( wxT( "Too large" ) ) );

    // Shift+G hides the gauge, the rule with it
    route.isLengthGaugeShown = false;
    BOOST_CHECK( !BuildHeadsUpRouteLines( route, EDA_UNITS::MM ).back().Contains( wxT( "Skew" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()


BOOST_FIXTURE_TEST_SUITE( HeadsUpLengthEqualsDrc, LENGTH_RULE_FIXTURE )


BOOST_AUTO_TEST_CASE( ATwoPadNet )
{
    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    const LENGTH_DELAY_STATS drc = drcMeasure( m_net );

    BOOST_CHECK_GT( drc.TotalLength(), mm( 20 ) );
    BOOST_CHECK_EQUAL( line.TotalLength(), drc.TotalLength() );
    BOOST_CHECK_EQUAL( line.TotalDelay(), drc.TotalDelay() );
}


BOOST_AUTO_TEST_CASE( ARouteStartedFromTheMiddleOfATrack )
{
    // The router splits the track it starts from, taking it out of its world and putting back its two halves: the
    // track the board still holds must not be counted beside them
    addTrack( m_start->GetPosition(), VECTOR2I( mm( 15 ), mm( 10 ) ), m_net );

    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    // The commit's loop removal would also take the half left dangling, which no line can see coming
    m_settings.SetRemoveLoops( false );

    m_iface.SetBoard( &m_board );
    m_router.SetInterface( &m_iface );
    m_router.LoadSettings( &m_settings );
    m_router.SetMode( PNS::PNS_MODE_ROUTE_SINGLE );
    m_router.ClearWorld();
    m_router.SyncWorld();

    const VECTOR2I      middle( mm( 10 ), mm( 10 ) );
    PNS::ITEM*          start = m_router.GetWorld()->FindItemByParent( m_board.Tracks().back() );
    PNS::SIZES_SETTINGS sizes( m_router.Sizes() );

    BOOST_REQUIRE( start );
    m_iface.SetStartLayerFromPCBNew( F_Cu );
    BOOST_REQUIRE( m_iface.ImportSizes( sizes, start, nullptr, middle ) );
    m_router.UpdateSizes( sizes );
    BOOST_REQUIRE( m_router.StartRouting( middle, start, m_iface.GetPNSLayerFromBoardLayer( F_Cu ) ) );

    // Away from the track and round to the end pad
    m_router.Move( VECTOR2I( mm( 10 ), mm( 20 ) ), nullptr );
    m_router.FixRoute( VECTOR2I( mm( 10 ), mm( 20 ) ), nullptr, false, false );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    PNS::NODE::ITEM_VECTOR removed;
    PNS::NODE::ITEM_VECTOR added;
    m_router.Placer()->CurrentNode()->GetUpdatedItems( removed, added );
    BOOST_REQUIRE_EQUAL( removed.size(), 1 );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    BOOST_CHECK_EQUAL( line.TotalLength(), drcMeasure( m_net ).TotalLength() );
}


BOOST_AUTO_TEST_CASE( ABranchedNet )
{
    // A stub off the end pad, as on the board of #218
    addTrack( m_end->GetPosition(), m_end->GetPosition() + VECTOR2I( 0, mm( 3.81 ) ), m_net );

    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    BOOST_CHECK_EQUAL( line.TotalLength(), drcMeasure( m_net ).TotalLength() );
}


BOOST_AUTO_TEST_CASE( ANetWithVias )
{
    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );

    // Down to the back and up again, by two vias of the route's own
    placeVia( VECTOR2I( mm( 15 ), mm( 10 ) ), F_Cu, B_Cu );
    placeVia( VECTOR2I( mm( 25 ), mm( 10 ) ), B_Cu, F_Cu );

    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    const LENGTH_DELAY_STATS drc = drcMeasure( m_net );

    BOOST_CHECK_EQUAL( drc.NumVias, 2 );
    BOOST_CHECK_GT( drc.ViaLength, 0 );
    BOOST_CHECK_EQUAL( line.NumVias, drc.NumVias );
    BOOST_CHECK_EQUAL( line.TotalLength(), drc.TotalLength() );
}


BOOST_AUTO_TEST_CASE( AViaThatJoinsOnlyTwoOfFourLayers )
{
    m_board.SetCopperLayerCount( 4 );

    // The end pad goes through every layer, so that the route can reach it on the first inner layer
    m_end->SetAttribute( PAD_ATTRIB::PTH );
    m_end->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    m_end->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 2 ), mm( 2 ) ) );
    m_end->SetDrillSize( VECTOR2I( mm( 1 ), mm( 1 ) ) );
    m_end->SetLayerSet( PAD::PTHMask() );

    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );

    placeVia( VECTOR2I( mm( 20 ), mm( 10 ) ), F_Cu, In1_Cu );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    const LENGTH_DELAY_STATS drc = drcMeasure( m_net );
    const int                frontToInner = m_board.GetLengthCalculation()->StackupHeight( F_Cu, In1_Cu );

    BOOST_CHECK_EQUAL( drc.NumVias, 1 );
    BOOST_CHECK_EQUAL( drc.ViaLength, frontToInner );
    BOOST_CHECK_LT( frontToInner, m_board.GetLengthCalculation()->StackupHeight( F_Cu, B_Cu ) );
    BOOST_CHECK_EQUAL( line.ViaLength, drc.ViaLength );
    BOOST_CHECK_EQUAL( line.TotalLength(), drc.TotalLength() );
}


BOOST_AUTO_TEST_CASE( ANetWithPadToDieLength )
{
    m_start->SetPadToDieLength( mm( 2 ) );

    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    const LENGTH_DELAY_STATS drc = drcMeasure( m_net );

    BOOST_CHECK_EQUAL( drc.PadToDieLength, mm( 2 ) );
    BOOST_CHECK_EQUAL( line.TotalLength(), drc.TotalLength() );
}


BOOST_AUTO_TEST_CASE( APairsTwoMembers )
{
    const std::vector<BOARD_CONNECTED_ITEM*> positive = itemsOf( m_pairNets[0] );
    const std::vector<BOARD_CONNECTED_ITEM*> negative = itemsOf( m_pairNets[1] );

    startRoute( m_pairStarts[0], PNS::PNS_MODE_ROUTE_DIFF_PAIR );
    m_router.Move( m_pairEnds[0]->GetPosition(), m_router.GetWorld()->FindItemByParent( m_pairEnds[0] ) );

    const LENGTH_DELAY_STATS linePositive = lineMeasure( positive, m_pairNets[0] );
    const LENGTH_DELAY_STATS lineNegative = lineMeasure( negative, m_pairNets[1] );

    finishAt( m_pairEnds[0] );

    const LENGTH_DELAY_STATS drcPositive = drcMeasure( m_pairNets[0] );
    const LENGTH_DELAY_STATS drcNegative = drcMeasure( m_pairNets[1] );

    BOOST_CHECK_GT( drcPositive.TotalLength(), mm( 15 ) );
    BOOST_CHECK_EQUAL( linePositive.TotalLength(), drcPositive.TotalLength() );
    BOOST_CHECK_EQUAL( lineNegative.TotalLength(), drcNegative.TotalLength() );
}


BOOST_AUTO_TEST_CASE( ATwoPadNetAsTheTunerMeasuresIt )
{
    const std::vector<BOARD_CONNECTED_ITEM*> before = itemsOf( m_net );

    startRoute( m_start, PNS::PNS_MODE_ROUTE_SINGLE );
    m_router.Move( m_end->GetPosition(), m_router.GetWorld()->FindItemByParent( m_end ) );

    const LENGTH_DELAY_STATS line = lineMeasure( before, m_net );

    finishAt( m_end );

    // The tuner measures the routed path between its two pads, which on a two-pad net is the whole net
    PNS::ITEM_SET path;

    m_router.ClearWorld();
    m_router.SyncWorld();

    for( PCB_TRACK* track : m_board.Tracks() )
    {
        if( track->GetNet() == m_net )
        {
            if( PNS::ITEM* item = m_router.GetWorld()->FindItemByParent( track ) )
            {
                if( PNS::LINKED_ITEM* linked = dynamic_cast<PNS::LINKED_ITEM*>( item ) )
                {
                    path.Add( m_router.GetWorld()->AssembleLine( linked ) );
                    break;
                }
            }
        }
    }

    BOOST_REQUIRE( path.Size() == 1 );

    const PNS::SOLID* startSolid = static_cast<const PNS::SOLID*>( m_router.GetWorld()->FindItemByParent( m_start ) );
    const PNS::SOLID* endSolid = static_cast<const PNS::SOLID*>( m_router.GetWorld()->FindItemByParent( m_end ) );
    const long long   tuner = m_iface.CalculateRoutedPathLength( path, startSolid, endSolid, m_net->GetNetClass() );

    BOOST_TEST_MESSAGE( "line " << line.TotalLength() << ", tuner " << tuner );
    BOOST_CHECK_EQUAL( line.TotalLength(), tuner );
}


BOOST_AUTO_TEST_SUITE_END()

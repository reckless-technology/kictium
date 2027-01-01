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
 * The lengths the skew display compares: each pad's inner length once, an arc along its curve, and no index past the
 * end of a track (#1221).
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <board.h>
#include <netinfo.h>
#include <router/pns_kicad_iface.h>
#include <router/pns_line.h>
#include <router/pns_solid.h>
#include <tools/diff_phase_skew_tool.h>

#include <memory>

struct DIFF_PHASE_SKEW_TEST_ACCESS
{
    DIFF_PHASE_SKEW_TOOL tool;
    BOARD                board;
    PNS_KICAD_IFACE      iface;
    PNS::SOLID           pads[4];
    NETINFO_ITEM*        nets[2];

    DIFF_PHASE_SKEW_TEST_ACCESS()
    {
        for( int i : { 0, 1 } )
        {
            nets[i] = new NETINFO_ITEM( &board, i ? wxS( "N" ) : wxS( "P" ), i + 1 );
            board.Add( nets[i] );
        }

        iface.SetBoard( &board );
        tool.m_board = &board;
        tool.m_iface = &iface;
        tool.m_selectedStartPad = &pads[0];
        tool.m_selectedEndPad = &pads[1];
        tool.m_coupledStartPad = &pads[2];
        tool.m_coupledEndPad = &pads[3];
        tool.m_originFirst = { 0, 0 };
        tool.m_originSecond = { 0, pcbIUScale.mmToIU( 1 ) };
    }

    /// Run the tool's length calculation on the two tracks, each given as one line
    void measure( const SHAPE_LINE_CHAIN& aSelected, const SHAPE_LINE_CHAIN& aCoupled )
    {
        auto one = [&]( const SHAPE_LINE_CHAIN& aChain, int aNet, auto& aItems, auto& aDetails, auto& aCumulative,
                        auto& aStartEnd )
        {
            PNS::LINE line;
            line.SetShape( aChain );
            line.SetWidth( pcbIUScale.mmToIU( 0.2 ) );
            line.SetLayer( 0 );

            PNS::ITEM_SET path;
            path.Add( line );

            tool.buildLengthDelayItems( path, &pads[2 * aNet], &pads[2 * aNet + 1], nets[aNet], aItems, aDetails );
            aCumulative = DIFF_PHASE_SKEW_TOOL::buildCumulativeLengthsAndDelays( aItems, aDetails, &pads[2 * aNet],
                                                                                 &pads[2 * aNet + 1], aStartEnd );
        };

        one( aSelected, 0, tool.m_selectedLengthDelayItems, tool.m_selectedLengthDelayDetails,
             tool.m_selectedCumulative, tool.m_selectedStartEndDetails );
        one( aCoupled, 1, tool.m_coupledLengthDelayItems, tool.m_coupledLengthDelayDetails, tool.m_coupledCumulative,
             tool.m_coupledStartEndDetails );
    }
    std::vector<PARALLEL_RUN> runs() const { return tool.findParallelRuns(); }

    /// The lengths and delays relative to the other track which the tool shows along one of them
    std::vector<KNOWN_RELATIVE_POINT> known( int aNet )
    {
        tool.buildKnownRelativePoints( runs() );
        return aNet ? tool.m_coupledKnownPoints : tool.m_selectedKnownPoints;
    }

    /// Leave copies of the coupled track's last item past its end, where a search which runs on would find them
    void leaveItemsPastTheCoupledTrack()
    {
        const LENGTH_DELAY_CALCULATION_ITEM last = tool.m_coupledLengthDelayItems.back();

        for( int i = 0; i < 16; ++i )
            tool.m_coupledLengthDelayItems.push_back( last );
    }

    int64_t selectedLength() const { return tool.m_selectedCumulative.back().m_Length; }

    std::pair<std::size_t, std::size_t> itemCounts() const
    {
        return { tool.m_selectedCumulative.size(), tool.m_coupledCumulative.size() };
    }

    /// Build a new overlay with a segment of the old one hovered, and return what is hovered then
    std::size_t hoveredAfterNewOverlay()
    {
        tool.m_segmentForStatisticsDisplay = { 100, true };
        tool.buildDiffOverlaySegments( pcbIUScale.mmToIU( 0.05 ) );
        return tool.m_segmentForStatisticsDisplay.first;
    }
};

namespace
{

SHAPE_LINE_CHAIN polyline( std::initializer_list<std::pair<double, double>> aPointsMm )
{
    SHAPE_LINE_CHAIN chain;

    for( const auto& [x, y] : aPointsMm )
        chain.Append( pcbIUScale.mmToIU( x ), pcbIUScale.mmToIU( y ) );

    return chain;
}

} // namespace

BOOST_AUTO_TEST_SUITE( DiffPhaseSkew )

BOOST_AUTO_TEST_CASE( StartPadInnerLengthCountsOnce )
{
    auto t = std::make_unique<DIFF_PHASE_SKEW_TEST_ACCESS>();

    for( int i : { 0, 2 } )
    {
        t->pads[i].SetPos( { 0, pcbIUScale.mmToIU( i / 2 ) } );
        t->pads[i + 1].SetPos( { pcbIUScale.mmToIU( 10 ), pcbIUScale.mmToIU( i / 2 ) } );
    }

    // Two equal tracks side by side, 1 mm more inside the first one's start pad: it is 1 mm longer everywhere
    t->pads[0].SetPadToDie( pcbIUScale.mmToIU( 1 ) );
    t->pads[0].SetPadToDieDelay( 7000 );
    t->measure( polyline( { { 0, 0 }, { 10, 0 } } ), polyline( { { 0, 1 }, { 10, 1 } } ) );

    BOOST_REQUIRE( !t->known( 0 ).empty() );

    for( const KNOWN_RELATIVE_POINT& point : t->known( 0 ) )
    {
        BOOST_CHECK_EQUAL( point.RelativeLengthBefore, pcbIUScale.mmToIU( 1 ) );
        BOOST_CHECK_EQUAL( point.RelativeDelayBefore, 7000 );
    }

    for( const KNOWN_RELATIVE_POINT& point : t->known( 1 ) )
        BOOST_CHECK_EQUAL( point.RelativeLengthBefore, -pcbIUScale.mmToIU( 1 ) );
}

BOOST_AUTO_TEST_CASE( ArcsAreMeasuredAlongTheCurve )
{
    auto t = std::make_unique<DIFF_PHASE_SKEW_TEST_ACCESS>();

    // 1 mm straight, two half circles of radius 5 mm which meet, and 1 mm straight
    const int       mm = pcbIUScale.mmToIU( 1 );
    const SHAPE_ARC first( VECTOR2I( mm, 0 ), VECTOR2I( 6 * mm, -5 * mm ), VECTOR2I( 11 * mm, 0 ), 0 );
    const SHAPE_ARC second( VECTOR2I( 11 * mm, 0 ), VECTOR2I( 16 * mm, 5 * mm ), VECTOR2I( 21 * mm, 0 ), 0 );

    SHAPE_LINE_CHAIN chain;
    chain.Append( 0, 0 );
    chain.Append( first );
    chain.Append( second );
    chain.Append( 22 * mm, 0 );

    t->measure( chain, polyline( { { 0, 8 }, { 22, 8 } } ) );

    const double expected = 2.0 * mm + 2.0 * M_PI * 5.0 * mm;

    // To 10 nm, the rounding of an arc given by three points on a 1 nm grid
    BOOST_CHECK_SMALL( static_cast<double>( t->selectedLength() ) - expected, 10.0 );
}

BOOST_AUTO_TEST_CASE( LeadInIsSearchedOnlyAsFarAsTheCoupledTrackGoes )
{
    auto t = std::make_unique<DIFF_PHASE_SKEW_TEST_ACCESS>();

    // The first track comes in along three segments before it runs beside the second, which is one segment.  The
    // first of the three is parallel to that one, further off than a coupled pair but no further than the start pads.
    t->pads[0].SetPos( { pcbIUScale.mmToIU( 8 ), pcbIUScale.mmToIU( 6 ) } );
    t->pads[2].SetPos( { pcbIUScale.mmToIU( 6 ), pcbIUScale.mmToIU( 1 ) } );
    t->measure( polyline( { { 8, 6 }, { 14, 6 }, { 2, 3 }, { 3, 0 }, { 16, 0 } } ),
                polyline( { { 6, 1 }, { 16, 1 } } ) );
    t->leaveItemsPastTheCoupledTrack();

    const std::vector<PARALLEL_RUN> runs = t->runs();
    const auto [selectedCount, coupledCount] = t->itemCounts();

    BOOST_REQUIRE( !runs.empty() );

    for( const PARALLEL_RUN& run : runs )
    {
        BOOST_CHECK_LT( run.segA, selectedCount );
        BOOST_CHECK_LT( run.segB, coupledCount );
    }
}

BOOST_AUTO_TEST_CASE( NewOverlayForgetsTheHoveredSegment )
{
    auto t = std::make_unique<DIFF_PHASE_SKEW_TEST_ACCESS>();

    BOOST_CHECK_EQUAL( t->hoveredAfterNewOverlay(), std::numeric_limits<std::size_t>::max() );
}

BOOST_AUTO_TEST_SUITE_END()

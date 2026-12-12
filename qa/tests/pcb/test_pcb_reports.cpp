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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <board_stackup_manager/board_stackup.h>
#include <drc/drc_item.h>
#include <footprint.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <tools/pcb_board_report.h>
#include <tools/pcb_measure_model.h>
#include <tools/pcb_netlist_status.h>


namespace
{
constexpr int MM = 1000000; // internal units in a millimeter

/// A plated through-hole pad of 1.6 mm with a 0.8 mm hole, on a footprint of its own, on a net
PAD* addHolePad( BOARD& aBoard, const wxString& aReference, double aXMm, double aYMm, NETINFO_ITEM* aNet )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetReference( aReference );
    footprint->SetPosition( VECTOR2I( KiROUND( aXMm * MM ), KiROUND( aYMm * MM ) ) );

    PAD* pad = new PAD( footprint );
    pad->SetNumber( wxS( "1" ) );
    pad->SetAttribute( PAD_ATTRIB::PTH );
    pad->SetLayerSet( PAD::PTHMask() );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( 1600000, 1600000 ) );
    pad->SetDrillSize( VECTOR2I( 800000, 800000 ) );
    pad->SetPosition( footprint->GetPosition() );
    pad->SetNet( aNet );

    footprint->Add( pad );
    aBoard.Add( footprint );
    return pad;
}


/**
 * Net N1: pads R1 and R2, 5 mm apart, joined by a 5 mm track on F.Cu. Net N2: pads R3 and R4, 5 mm apart, with
 * nothing between them. A via of 0.4 mm drill 2 mm to the side of R1, on no net.
 */
struct REPORTS_BOARD
{
    REPORTS_BOARD()
    {
        board.SetCopperLayerCount( 2 );

        NETINFO_ITEM* n1 = new NETINFO_ITEM( &board, wxS( "N1" ), 1 );
        NETINFO_ITEM* n2 = new NETINFO_ITEM( &board, wxS( "N2" ), 2 );
        board.Add( n1 );
        board.Add( n2 );

        r1 = addHolePad( board, wxS( "R1" ), 0.0, 0.0, n1 );
        r2 = addHolePad( board, wxS( "R2" ), 5.0, 0.0, n1 );
        r3 = addHolePad( board, wxS( "R3" ), 0.0, 10.0, n2 );
        r4 = addHolePad( board, wxS( "R4" ), 5.0, 10.0, n2 );

        track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( 5 * MM, 0 ) );
        track->SetWidth( 250000 );
        track->SetLayer( F_Cu );
        track->SetNet( n1 );
        board.Add( track );

        via = new PCB_VIA( &board );
        via->SetPosition( VECTOR2I( 2 * MM, 2 * MM ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, 800000 );
        via->SetDrill( 400000 );
        via->SetLayerPair( F_Cu, B_Cu );
        board.Add( via );

        board.BuildConnectivity();
    }

    PCB_MARKER* addMarker( int aErrorCode, const BOARD_ITEM* aItem = nullptr )
    {
        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( aErrorCode );

        if( aItem )
            item->SetItems( aItem );

        PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( 0, 0 ) );
        board.Add( marker );
        return marker;
    }

    BOARD      board;
    PAD*       r1;
    PAD*       r2;
    PAD*       r3;
    PAD*       r4;
    PCB_TRACK* track;
    PCB_VIA*   via;
};


BOARD_REPORT_OPTIONS only( BOARD_REPORT_ITEM aItem )
{
    BOARD_REPORT_OPTIONS options;
    options.items.insert( aItem );
    return options;
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbReports )


BOOST_AUTO_TEST_CASE( TheChecklistHasTheFourNewItems )
{
    BOOST_CHECK_EQUAL( AllBoardReportItems().size(), 11u );
    BOOST_CHECK_EQUAL( BoardReportItemName( BOARD_REPORT_ITEM::RULE_VIOLATIONS ), wxS( "Rule Violations" ) );
    BOOST_CHECK_EQUAL( BoardReportItemName( BOARD_REPORT_ITEM::NET_LENGTHS ), wxS( "Net Lengths" ) );
    BOOST_CHECK_EQUAL( BoardReportItemName( BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES ),
                       wxS( "Hole to Hole Distances" ) );
    BOOST_CHECK_EQUAL( BoardReportItemName( BOARD_REPORT_ITEM::STACKUP_THICKNESSES ), wxS( "Stackup Thicknesses" ) );
}


BOOST_FIXTURE_TEST_CASE( NetStatusKnowsWhatIsRoutedAndWhatIsLeft, REPORTS_BOARD )
{
    const std::vector<NET_STATUS> statuses = CollectNetStatus( board );

    BOOST_REQUIRE_EQUAL( statuses.size(), 2u );

    BOOST_CHECK_EQUAL( statuses[0].name, wxS( "N1" ) );
    BOOST_CHECK_EQUAL( statuses[0].padCount, 2 );
    BOOST_CHECK_EQUAL( statuses[0].routedLength, 5 * MM );
    BOOST_CHECK( statuses[0].IsComplete() );
    BOOST_CHECK_EQUAL( statuses[0].layerLengths.at( F_Cu ), 5 * MM );

    BOOST_CHECK_EQUAL( statuses[1].name, wxS( "N2" ) );
    BOOST_CHECK_EQUAL( statuses[1].routedLength, 0 );
    BOOST_CHECK( !statuses[1].IsComplete() );
    BOOST_CHECK_EQUAL( statuses[1].unroutedConnections, 1 );
    BOOST_CHECK_EQUAL( statuses[1].unroutedLength, 5 * MM );
}


BOOST_FIXTURE_TEST_CASE( NetStatusCanBeLimitedToSomeNets, REPORTS_BOARD )
{
    const std::set<int> second = { 2 };
    const auto          statuses = CollectNetStatus( board, &second );

    BOOST_REQUIRE_EQUAL( statuses.size(), 1u );
    BOOST_CHECK_EQUAL( statuses[0].name, wxS( "N2" ) );
}


BOOST_FIXTURE_TEST_CASE( NetlistStatusReportSaysComplete, REPORTS_BOARD )
{
    const wxString report = BuildNetlistStatusReport( board, EDA_UNITS::MM );

    BOOST_CHECK( report.StartsWith( wxS( "Netlist Status\n--------------\n" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Nets with something on them: 2" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Complete nets: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Incomplete nets: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Connections left to route: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "N1: 2 pads, 0 vias, routed 5mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( "(F.Cu 5mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( ", complete" ) ) );
    BOOST_CHECK( report.Contains( wxS( "N2: 2 pads, 0 vias, routed 0mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( "incomplete: 1 connections left, 5mm" ) ) );
}


BOOST_AUTO_TEST_CASE( ReportsShowNetNamesAsTheyAreRead )
{
    // A slash inside a label is kept in the net name as {slash}, beside the sheet path's own slash (#472)
    BOARD board;
    board.SetCopperLayerCount( 2 );

    NETINFO_ITEM* net = new NETINFO_ITEM( &board, wxS( "/VPP{slash}MCLR" ), 1 );
    board.Add( net );
    addHolePad( board, wxS( "J1" ), 0.0, 0.0, net );
    addHolePad( board, wxS( "J2" ), 5.0, 0.0, net );
    board.BuildConnectivity();

    const wxString status = BuildNetlistStatusReport( board, EDA_UNITS::MM );
    const wxString lengths = BuildBoardReport( board, only( BOARD_REPORT_ITEM::NET_LENGTHS ) );

    BOOST_CHECK( status.Contains( wxS( "/VPP/MCLR: 2 pads" ) ) );
    BOOST_CHECK( lengths.Contains( wxS( "/VPP/MCLR: 0mm" ) ) );
    BOOST_CHECK( !status.Contains( wxS( "{slash}" ) ) );
    BOOST_CHECK( !lengths.Contains( wxS( "{slash}" ) ) );
}


BOOST_FIXTURE_TEST_CASE( SpecificationsCountTheNetsTheOtherReportsCount, REPORTS_BOARD )
{
    // The board's list holds the no-net entry too, which is no net (#472)
    BOOST_REQUIRE_EQUAL( board.GetNetCount(), 3u );

    const wxString specifications = BuildBoardReport( board, only( BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS ) );
    const wxString status = BuildNetlistStatusReport( board, EDA_UNITS::MM );

    BOOST_CHECK( specifications.Contains( wxS( "Nets: 2\n" ) ) );
    BOOST_CHECK( status.Contains( wxS( "Nets with something on them: 2" ) ) );
}


BOOST_AUTO_TEST_CASE( NetlistStatusOfAnEmptyBoardSaysSo )
{
    BOARD board;

    const wxString report = BuildNetlistStatusReport( board, EDA_UNITS::MM );

    BOOST_CHECK( report.Contains( wxS( "Nets with something on them: 0" ) ) );
    BOOST_CHECK( report.Contains( wxS( "There are no nets with anything on them." ) ) );
}


BOOST_FIXTURE_TEST_CASE( NetLengthsListTheLongestFirst, REPORTS_BOARD )
{
    const wxString report = BuildBoardReport( board, only( BOARD_REPORT_ITEM::NET_LENGTHS ) );

    BOOST_CHECK( report.Contains( wxS( "Nets: 2, total routed length 5mm" ) ) );

    const int n1 = report.Find( wxS( "N1: 5mm" ) );
    const int n2 = report.Find( wxS( "N2: 0mm" ) );

    BOOST_CHECK_GE( n1, 0 );
    BOOST_CHECK_GT( n2, n1 );
}


BOOST_FIXTURE_TEST_CASE( NetLengthsOfTheSelectionAreThoseOfItsNets, REPORTS_BOARD )
{
    BOARD_REPORT_OPTIONS options = only( BOARD_REPORT_ITEM::NET_LENGTHS );
    options.isSelectedOnly = true;
    options.selection.insert( r3 );

    const wxString report = BuildBoardReport( board, options );

    BOOST_CHECK( report.Contains( wxS( "Nets: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "N2: 0mm" ) ) );
    BOOST_CHECK( !report.Contains( wxS( "N1:" ) ) );
}


BOOST_FIXTURE_TEST_CASE( RuleViolationsAreTheMarkersOfTheLastRun, REPORTS_BOARD )
{
    BOARD_REPORT_OPTIONS options = only( BOARD_REPORT_ITEM::RULE_VIOLATIONS );

    BOOST_CHECK( BuildBoardReport( board, options ).Contains( wxS( "No violations on the board" ) ) );

    addMarker( DRCE_CLEARANCE, track );
    addMarker( DRCE_CLEARANCE, r3 );
    addMarker( DRCE_TRACK_WIDTH, track )->SetExcluded( true );

    const wxString report = BuildBoardReport( board, options );
    const wxString clearance = DRC_ITEM::Create( DRCE_CLEARANCE )->GetErrorText( true );

    BOOST_CHECK( report.Contains( wxS( "Errors: 2, warnings: 0, excluded: 1" ) ) );
    BOOST_CHECK( report.Contains( clearance + wxS( ": 2" ) ) );
    BOOST_CHECK( !report.Contains( DRC_ITEM::Create( DRCE_TRACK_WIDTH )->GetErrorText( true ) + wxS( ": " ) ) );
}


BOOST_FIXTURE_TEST_CASE( RuleViolationsOfTheSelectionAreThoseOnItsItems, REPORTS_BOARD )
{
    addMarker( DRCE_CLEARANCE, track );
    addMarker( DRCE_CLEARANCE, r3 );

    BOARD_REPORT_OPTIONS options = only( BOARD_REPORT_ITEM::RULE_VIOLATIONS );
    options.isSelectedOnly = true;
    options.selection.insert( r3->GetParentFootprint() ); // a footprint stands for its pads

    BOOST_CHECK( BuildBoardReport( board, options ).Contains( wxS( "Errors: 1, warnings: 0, excluded: 0" ) ) );
}


BOOST_FIXTURE_TEST_CASE( TheClosestHolesAreFoundFromTheirEdges, REPORTS_BOARD )
{
    const HOLE_SPACING spacing = FindSmallestHoleSpacing( board, BOARD_REPORT_OPTIONS() );

    // The via's 0.4 mm hole at (2, 2) and R1's 0.8 mm hole at the origin: 2.828 mm between centers less both radii
    BOOST_CHECK_EQUAL( spacing.holeCount, 5 );
    BOOST_REQUIRE( spacing.isFound );
    BOOST_CHECK_CLOSE( spacing.distance / static_cast<double>( MM ), 2.8284271 - 0.4 - 0.2, 0.01 );
    BOOST_CHECK_EQUAL( spacing.first, wxS( "pad R1-1" ) );
    BOOST_CHECK_EQUAL( spacing.second, wxS( "via at (2.000mm, 2.000mm)" ) );
}


BOOST_FIXTURE_TEST_CASE( HoleSpacingOfTheSelectionLooksAtItsHolesAgainstAll, REPORTS_BOARD )
{
    BOARD_REPORT_OPTIONS options;
    options.isSelectedOnly = true;
    options.selection.insert( r4 );

    // R4 at (5, 10): its nearest hole is R3 at (0, 10), 5 mm between centers, 0.8 mm hole each
    const HOLE_SPACING spacing = FindSmallestHoleSpacing( board, options );

    BOOST_REQUIRE( spacing.isFound );
    BOOST_CHECK_CLOSE( spacing.distance / static_cast<double>( MM ), 5.0 - 0.8, 0.01 );
}


BOOST_AUTO_TEST_CASE( HoleSpacingNeedsTwoHoles )
{
    BOARD board;
    addHolePad( board, wxS( "R1" ), 0.0, 0.0, nullptr );

    const HOLE_SPACING spacing = FindSmallestHoleSpacing( board, BOARD_REPORT_OPTIONS() );

    BOOST_CHECK_EQUAL( spacing.holeCount, 1 );
    BOOST_CHECK( !spacing.isFound );
    BOOST_CHECK( BuildBoardReport( board, only( BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES ) )
                         .Contains( wxS( "Fewer than two holes" ) ) );
}


BOOST_FIXTURE_TEST_CASE( HoleToHoleReportQuotesTheRuleAndTheLastRun, REPORTS_BOARD )
{
    addMarker( DRCE_DRILLED_HOLES_TOO_CLOSE );
    addMarker( DRCE_DRILLED_HOLES_COLOCATED );
    addMarker( DRCE_DRILLED_HOLES_COLOCATED )->SetExcluded( true );

    const wxString report = BuildBoardReport( board, only( BOARD_REPORT_ITEM::HOLE_TO_HOLE_DISTANCES ) );

    BOOST_CHECK( report.Contains( wxS( "Drilled holes: 5" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Smallest hole to hole distance: 2.228mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( "between pad R1-1 and via at (2.000mm, 2.000mm)" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Hole to hole rule minimum: " ) ) );
    BOOST_CHECK( report.Contains( wxS( "Design Rule Check: 1 holes too close, 1 at the same place" ) ) );
}


BOOST_FIXTURE_TEST_CASE( StackupThicknessesAreTheStackupsOwn, REPORTS_BOARD )
{
    BOARD_DESIGN_SETTINGS& settings = board.GetDesignSettings();

    settings.GetStackupDescriptor().BuildDefaultStackupList( &settings, 2 );

    const wxString report = BuildBoardReport( board, only( BOARD_REPORT_ITEM::STACKUP_THICKNESSES ) );
    const int      total = settings.GetStackupDescriptor().BuildBoardThicknessFromStackup();

    BOOST_CHECK( report.Contains( wxS( "F.Cu: 0.035mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( "B.Cu: 0.035mm" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Total of the stackup: " ) + FormatMeasureValue( total, EDA_UNITS::MM ) ) );
    BOOST_CHECK( report.Contains( wxS( "Board thickness setting: " ) ) );

    // The stackup is the board's, so the selection does not narrow it
    BOARD_REPORT_OPTIONS options = only( BOARD_REPORT_ITEM::STACKUP_THICKNESSES );
    options.isSelectedOnly = true;
    options.selection.insert( via );

    BOOST_CHECK( BuildBoardReport( board, options ).Contains( wxS( "F.Cu: 0.035mm" ) ) );
}


BOOST_AUTO_TEST_CASE( StackupOfABoardWithNoneSaysSo )
{
    BOARD board;
    board.GetDesignSettings().GetStackupDescriptor().RemoveAll();

    BOOST_CHECK( BuildBoardReport( board, only( BOARD_REPORT_ITEM::STACKUP_THICKNESSES ) )
                         .Contains( wxS( "The board has no stackup layers" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

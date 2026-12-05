/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_track.h>
#include <tools/pcb_board_report.h>
#include <tools/pcb_measure_model.h>
#include <widgets/pcb_heads_up_model.h>


namespace
{
constexpr int MM = 1000000; // internal units in a millimeter

/// A round surface-mount pad of @a aDiameterMm on F.Cu, on a footprint of its own at the pad's position
PAD* addRoundPad( BOARD& aBoard, const wxString& aReference, double aXMm, double aYMm, double aDiameterMm )
{
    FOOTPRINT* footprint = new FOOTPRINT( &aBoard );
    footprint->SetReference( aReference );
    footprint->SetPosition( VECTOR2I( KiROUND( aXMm * MM ), KiROUND( aYMm * MM ) ) );

    PAD* pad = new PAD( footprint );
    pad->SetNumber( wxS( "1" ) );
    pad->SetAttribute( PAD_ATTRIB::SMD );
    pad->SetLayerSet( PAD::SMDMask() );
    pad->SetShape( PADSTACK::ALL_LAYERS, PAD_SHAPE::CIRCLE );
    pad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( KiROUND( aDiameterMm * MM ), KiROUND( aDiameterMm * MM ) ) );
    pad->SetPosition( footprint->GetPosition() );

    footprint->Add( pad );
    aBoard.Add( footprint );
    return pad;
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbMeasure )


// The numbers of the Altium Designer capture: 680 mil by 460 mil
BOOST_AUTO_TEST_CASE( DistanceLineMatchesTheCapture )
{
    const MEASURE_DISTANCE_RESULT result{ VECTOR2I( 0, 0 ), VECTOR2I( 17272000, 11684000 ) };

    BOOST_CHECK_EQUAL( result.DeltaX(), 17272000 );
    BOOST_CHECK_EQUAL( result.DeltaY(), 11684000 );
    BOOST_CHECK_EQUAL( BuildMeasureDistanceHeadsUpLine( result, EDA_UNITS::MM ),
                       wxS( "Distance:20.853mm (820.975mil)  Dx:17.272mm (680mil)  Dy:11.684mm (460mil)" ) );
}


BOOST_AUTO_TEST_CASE( TheCurrentUnitComesFirst )
{
    const MEASURE_DISTANCE_RESULT result{ VECTOR2I( 0, 0 ), VECTOR2I( 17272000, 11684000 ) };

    BOOST_CHECK_EQUAL( BuildMeasureDistanceHeadsUpLine( result, EDA_UNITS::MILS ),
                       wxS( "Distance:820.975mil (20.853mm)  Dx:680mil (17.272mm)  Dy:460mil (11.684mm)" ) );
}


BOOST_AUTO_TEST_CASE( DistanceIsTheSameBackwardsAndNeverNegative )
{
    const MEASURE_DISTANCE_RESULT forward{ VECTOR2I( 1 * MM, 2 * MM ), VECTOR2I( 4 * MM, 6 * MM ) };
    const MEASURE_DISTANCE_RESULT backward{ forward.end, forward.start };

    BOOST_CHECK_EQUAL( forward.Distance(), 5.0 * MM );
    BOOST_CHECK_EQUAL( backward.Distance(), forward.Distance() );
    BOOST_CHECK_EQUAL( backward.DeltaX(), 3 * MM );
    BOOST_CHECK_EQUAL( backward.DeltaY(), 4 * MM );
}


BOOST_AUTO_TEST_CASE( DistanceBoxListsThreeDistancesThenTheShiftCLine )
{
    const MEASURE_DISTANCE_RESULT result{ VECTOR2I( 0, 0 ), VECTOR2I( 17272000, 11684000 ) };
    const std::vector<wxString>   lines = BuildMeasureDistanceBoxLines( result, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 5u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Distance: 20.853mm (820.975mil)" ) );
    BOOST_CHECK_EQUAL( lines[1], wxS( "X Distance: 17.272mm (680mil)" ) );
    BOOST_CHECK_EQUAL( lines[2], wxS( "Y Distance: 11.684mm (460mil)" ) );
    BOOST_CHECK_EQUAL( lines[4], wxS( "Press Shift+C to clear previous measurements" ) );
}


BOOST_AUTO_TEST_CASE( HeadsUpSaysThePromptThenTheDistance )
{
    HEADS_UP_MEASURE measure;
    measure.prompt = wxS( "Select Measure End Point" );

    BOOST_CHECK_EQUAL( BuildHeadsUpMeasureLines( measure, EDA_UNITS::MM ).size(), 1u );

    measure.distance = MEASURE_DISTANCE_RESULT{ VECTOR2I( 0, 0 ), VECTOR2I( 3 * MM, 4 * MM ) };

    const std::vector<wxString> lines = BuildHeadsUpMeasureLines( measure, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 2u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Select Measure End Point" ) );
    BOOST_CHECK( lines[1].StartsWith( wxS( "Distance:5mm (196.85mil)" ) ) );
}


BOOST_AUTO_TEST_CASE( DistanceLeavesALineAndTwoDimensionTags )
{
    const MEASURE_DISTANCE_RESULT  result{ VECTOR2I( 0, 0 ), VECTOR2I( 17272000, 11684000 ) };
    const std::vector<MEASURE_TAG> tags = BuildDistanceTags( result );

    BOOST_REQUIRE_EQUAL( tags.size(), 3u );
    BOOST_CHECK( tags[0].kind == MEASURE_TAG::KIND::LINE );
    BOOST_CHECK( tags[1].kind == MEASURE_TAG::KIND::DIMENSION );
    BOOST_CHECK( tags[2].kind == MEASURE_TAG::KIND::DIMENSION );

    // X along the start's row, Y up the end's column
    BOOST_CHECK_EQUAL( BuildMeasureTagText( tags[1], EDA_UNITS::MM ), wxS( "17.272mm (680mil)" ) );
    BOOST_CHECK_EQUAL( BuildMeasureTagText( tags[2], EDA_UNITS::MM ), wxS( "11.684mm (460mil)" ) );
    BOOST_CHECK_EQUAL( BuildMeasureTagText( tags[0], EDA_UNITS::MILS ), wxS( "820.975mil (20.853mm)" ) );
}


BOOST_AUTO_TEST_CASE( ClearanceBetweenTwoPadsIsEdgeToEdge )
{
    BOARD board;
    PAD*  first = addRoundPad( board, wxS( "R1" ), 0.0, 0.0, 1.0 );
    PAD*  second = addRoundPad( board, wxS( "R2" ), 2.12, 0.0, 1.0 );

    const std::optional<MEASURE_CLEARANCE_RESULT> result = MeasureClearance( *first, *second, F_Cu );

    BOOST_REQUIRE( result );
    BOOST_CHECK_CLOSE( static_cast<double>( result->distance ), 1.12 * MM, 0.1 );
    BOOST_CHECK_EQUAL( FormatMeasureValue( result->distance, EDA_UNITS::MM ), wxS( "1.12mm (44.094mil)" ) );

    // The line runs from one edge to the other, along the row of the centers
    BOOST_CHECK_CLOSE( static_cast<double>( result->pointOnFirst.x ), 0.5 * MM, 0.5 );
    BOOST_CHECK_CLOSE( static_cast<double>( result->pointOnSecond.x ), 1.62 * MM, 0.5 );
}


BOOST_AUTO_TEST_CASE( ClearanceIsZeroWhenPadsOverlap )
{
    BOARD board;
    PAD*  first = addRoundPad( board, wxS( "R1" ), 0.0, 0.0, 1.0 );
    PAD*  second = addRoundPad( board, wxS( "R2" ), 0.5, 0.0, 1.0 );

    const std::optional<MEASURE_CLEARANCE_RESULT> result = MeasureClearance( *first, *second, F_Cu );

    BOOST_REQUIRE( result );
    BOOST_CHECK_EQUAL( result->distance, 0 );
}


BOOST_AUTO_TEST_CASE( ClearanceBetweenATrackAndAPadAccountsForTheTrackWidth )
{
    BOARD board;
    PAD*  pad = addRoundPad( board, wxS( "R1" ), 0.0, 0.0, 1.0 );

    PCB_TRACK* track = new PCB_TRACK( &board );
    track->SetStart( VECTOR2I( 3 * MM, -2 * MM ) );
    track->SetEnd( VECTOR2I( 3 * MM, 2 * MM ) );
    track->SetWidth( 400000 );
    track->SetLayer( F_Cu );
    board.Add( track );

    const std::optional<MEASURE_CLEARANCE_RESULT> result = MeasureClearance( *pad, *track, F_Cu );

    // 3 mm between the centers, less the pad's radius and the track's half width
    BOOST_REQUIRE( result );
    BOOST_CHECK_CLOSE( static_cast<double>( result->distance ), 2.3 * MM, 0.1 );
}


BOOST_AUTO_TEST_CASE( ItemsAreDescribedLikeTheCaptureDoes )
{
    BOARD board;
    PAD*  pad = addRoundPad( board, wxS( "R1" ), 12.7, 34.2, 1.0 );

    BOOST_CHECK_EQUAL( DescribeMeasuredItem( *pad, F_Cu, VECTOR2D( 12.7 * MM, 34.2 * MM ), EDA_UNITS::MM ),
                       wxS( "Pad R1-1(12.7mm,34.2mm) on F.Cu" ) );

    pad->SetAttribute( PAD_ATTRIB::PTH );
    pad->SetLayerSet( PAD::PTHMask() );

    BOOST_CHECK_EQUAL( DescribeMeasuredItem( *pad, F_Cu, VECTOR2D( 12.7 * MM, 34.2 * MM ), EDA_UNITS::MM ),
                       wxS( "Pad R1-1(12.7mm,34.2mm) on Multi-Layer" ) );
}


BOOST_AUTO_TEST_CASE( ClearanceBoxHasTheTwoItemsAndTheDistance )
{
    const std::vector<wxString> lines =
            BuildClearanceBoxLines( wxS( "Pad R1-1(0mm,0mm) on Multi-Layer" ),
                                    wxS( "Pad R2-1(2.12mm,0mm) on Multi-Layer" ), 1120000, EDA_UNITS::MM );

    BOOST_REQUIRE_EQUAL( lines.size(), 2u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Clearance between Pad R1-1(0mm,0mm) on Multi-Layer and Pad R2-1(2.12mm,0mm) "
                                      "on Multi-Layer" ) );
    BOOST_CHECK_EQUAL( lines[1], wxS( "1.12mm (44.094mil)" ) );
}


BOOST_AUTO_TEST_CASE( TagColorsDifferByLuminanceFromEachOtherAndFromTheBoard )
{
    // The Kictium canvas color, and the black and white a theme can fall back to
    const KIGFX::COLOR4D reckless( 0x1b / 255.0, 0x1a / 255.0, 0x1d / 255.0, 1.0 );
    const KIGFX::COLOR4D black( 0.0, 0.0, 0.0, 1.0 );
    const KIGFX::COLOR4D white( 1.0, 1.0, 1.0, 1.0 );

    for( const KIGFX::COLOR4D& background : { reckless, black, white } )
    {
        const MEASURE_TAG_COLORS colors = MeasureTagColors( background );

        BOOST_CHECK_GE( ContrastRatio( colors.line, colors.dimension ), 3.0 );
        BOOST_CHECK_GE( ContrastRatio( colors.line, background ), 3.0 );
        BOOST_CHECK_GE( ContrastRatio( colors.dimension, background ), 3.0 );
    }

    BOOST_CHECK_CLOSE( ContrastRatio( black, white ), 21.0, 0.01 );
}


BOOST_AUTO_TEST_SUITE_END()


namespace
{
/// Two footprints with a pad each, one via and one track on a two-layer board
struct REPORT_BOARD
{
    REPORT_BOARD()
    {
        board.SetCopperLayerCount( 2 );
        first = addRoundPad( board, wxS( "R1" ), 0.0, 0.0, 1.0 );
        second = addRoundPad( board, wxS( "R2" ), 5.0, 0.0, 1.0 );

        via = new PCB_VIA( &board );
        via->SetPosition( VECTOR2I( 2 * MM, 2 * MM ) );
        via->SetWidth( PADSTACK::ALL_LAYERS, 800000 );
        via->SetDrill( 400000 );
        via->SetLayerPair( F_Cu, B_Cu );
        board.Add( via );

        track = new PCB_TRACK( &board );
        track->SetStart( VECTOR2I( 0, 0 ) );
        track->SetEnd( VECTOR2I( 5 * MM, 0 ) );
        track->SetWidth( 250000 );
        track->SetLayer( F_Cu );
        board.Add( track );
    }

    BOARD      board;
    PAD*       first;
    PAD*       second;
    PCB_VIA*   via;
    PCB_TRACK* track;
};
} // namespace


BOOST_AUTO_TEST_SUITE( PcbBoardReport )


BOOST_AUTO_TEST_CASE( TheChecklistHasEveryItemOnce )
{
    BOOST_CHECK_EQUAL( AllBoardReportItems().size(), 11u );

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
        BOOST_CHECK( !BoardReportItemName( item ).IsEmpty() );
}


BOOST_FIXTURE_TEST_CASE( NothingTickedReportsNoSection, REPORT_BOARD )
{
    BOARD_REPORT_OPTIONS options;

    const wxString report = BuildBoardReport( board, options );

    BOOST_CHECK( report.Contains( wxS( "Board Report" ) ) );
    BOOST_CHECK( !report.Contains( wxS( "Board Specifications" ) ) );
    BOOST_CHECK( !report.Contains( wxS( "Copper Area" ) ) );
}


BOOST_FIXTURE_TEST_CASE( EveryTickedItemMakesItsSection, REPORT_BOARD )
{
    BOARD_REPORT_OPTIONS options;

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
        options.items.insert( item );

    const wxString report = BuildBoardReport( board, options );

    for( BOARD_REPORT_ITEM item : AllBoardReportItems() )
        BOOST_CHECK_MESSAGE( report.Contains( BoardReportItemName( item ) ), BoardReportItemName( item ) );

    BOOST_CHECK( report.Contains( wxS( "Components: 2 (2 top, 0 bottom)" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Vias: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Tracks: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "F.Cu - B.Cu: 1 vias" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Via, round, 0.4mm (15.748mil): 1" ) ) );
}


BOOST_FIXTURE_TEST_CASE( AnnularRingOfTheViaIsHalfTheCopperLeftAroundTheHole, REPORT_BOARD )
{
    BOARD_REPORT_OPTIONS options;
    options.items.insert( BOARD_REPORT_ITEM::ANNULAR_RINGS );

    // 0.8 mm of copper around a 0.4 mm hole leaves 0.2 mm
    BOOST_CHECK( BuildBoardReport( board, options ).Contains( wxS( "Vias: 1, smallest 0.2mm (7.874mil)" ) ) );
}


BOOST_FIXTURE_TEST_CASE( CopperAreaCountsOverlapsOnce, REPORT_BOARD )
{
    BOARD_REPORT_OPTIONS options;
    options.items.insert( BOARD_REPORT_ITEM::COPPER_AREA );

    const wxString report = BuildBoardReport( board, options );

    // The track runs through both pads' centers: their copper is counted once, so the area is less than the sum
    BOOST_CHECK( report.Contains( wxS( "F.Cu: " ) ) );
    BOOST_CHECK( report.Contains( wxS( "B.Cu: " ) ) );

    const wxString topLine =
            report.AfterFirst( '\n' ).AfterFirst( '\n' ).AfterFirst( '\n' ).AfterFirst( '\n' ).BeforeFirst( '\n' );
    double area = 0.0;

    BOOST_REQUIRE( topLine.AfterFirst( ' ' ).BeforeFirst( ' ' ).ToCDouble( &area ) );

    const double pads = 2.0 * 3.14159265 * 0.5 * 0.5; // two 1 mm circles
    const double trackArea = 5.0 * 0.25;
    const double viaPlate = 3.14159265 * 0.4 * 0.4; // 0.8 mm across

    BOOST_CHECK_LT( area, pads + trackArea + viaPlate );
    BOOST_CHECK_GT( area, trackArea );
}


BOOST_FIXTURE_TEST_CASE( SelectedObjectsOnlyReportsTheSelection, REPORT_BOARD )
{
    BOARD_REPORT_OPTIONS options;
    options.items.insert( BOARD_REPORT_ITEM::BOARD_SPECIFICATIONS );
    options.isSelectedOnly = true;
    options.selection.insert( via );

    const wxString report = BuildBoardReport( board, options );

    BOOST_CHECK( report.Contains( wxS( "selected objects only" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Vias: 1" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Tracks: 0" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Pads: 0" ) ) );
    BOOST_CHECK( report.Contains( wxS( "Size: 0.8mm" ) ) );

    // A selected footprint stands for its pads
    options.selection.clear();
    options.selection.insert( first->GetParentFootprint() );

    const wxString byFootprint = BuildBoardReport( board, options );

    BOOST_CHECK( byFootprint.Contains( wxS( "Components: 1" ) ) );
    BOOST_CHECK( byFootprint.Contains( wxS( "Pads: 1" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

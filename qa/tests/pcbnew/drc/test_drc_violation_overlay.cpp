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
 * @file test_drc_violation_overlay.cpp
 * Test suite for the violation overlay's logic (design sections 5.3 and 7): the luminance and contrast of its colors,
 * which objects it recolors and which pattern each gets, and the gap text. What it draws is covered by the UI case.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <cmath>
#include <memory>

#include <board.h>
#include <drc/drc_item.h>
#include <drc/drc_violation_index.h>
#include <drc/drc_violation_overlay.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <layer_ids.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_painter.h>
#include <pcb_track.h>
#include <settings/color_settings.h>

using KIGFX::COLOR4D;


namespace
{
int mil( double aValue )
{
    return static_cast<int>( std::lround( aValue * pcbIUScale.IU_PER_MILS ) );
}


struct OVERLAY_FIXTURE
{
    OVERLAY_FIXTURE()
    {
        m_track = new PCB_TRACK( &m_board );
        m_track->SetStart( VECTOR2I( mil( 1000 ), mil( 1000 ) ) );
        m_track->SetEnd( VECTOR2I( mil( 1200 ), mil( 1000 ) ) );
        m_track->SetLayer( F_Cu );
        m_board.Add( m_track );

        m_via = new PCB_VIA( &m_board );
        m_via->SetPosition( VECTOR2I( mil( 1210 ), mil( 1000 ) ) );
        m_via->SetLayerPair( F_Cu, B_Cu );
        m_board.Add( m_via );

        m_bystander = new PCB_TRACK( &m_board );
        m_bystander->SetStart( VECTOR2I( mil( 1000 ), mil( 2000 ) ) );
        m_bystander->SetEnd( VECTOR2I( mil( 1200 ), mil( 2000 ) ) );
        m_bystander->SetLayer( F_Cu );
        m_board.Add( m_bystander );
    }

    PCB_MARKER* addClearance()
    {
        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
        item->SetItems( m_track, m_via );
        item->SetMeasurement( DRC_MEASUREMENT( mil( 8 ), mil( 5 ) ) );

        PCB_MARKER* marker = new PCB_MARKER( item, VECTOR2I( mil( 1205 ), mil( 1000 ) ) );
        m_board.Add( marker );
        return marker;
    }

    BOARD      m_board;
    PCB_TRACK* m_track;
    PCB_VIA*   m_via;
    PCB_TRACK* m_bystander;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DRCViolationOverlay )


BOOST_AUTO_TEST_CASE( LuminanceFollowsWcag )
{
    // The figures the design quotes (section 5.3): the DRC green 0.715, top copper red 0.213 and bottom blue 0.072
    BOOST_CHECK_CLOSE( DRC_VIOLATION_OVERLAY::RelativeLuminance( COLOR4D( 0.0, 1.0, 0.0, 1.0 ) ), 0.7152, 0.1 );
    BOOST_CHECK_CLOSE( DRC_VIOLATION_OVERLAY::RelativeLuminance( COLOR4D( 1.0, 0.0, 0.0, 1.0 ) ), 0.2126, 0.1 );
    BOOST_CHECK_CLOSE( DRC_VIOLATION_OVERLAY::RelativeLuminance( COLOR4D( 0.0, 0.0, 1.0, 1.0 ) ), 0.0722, 0.1 );
    BOOST_CHECK_CLOSE( DRC_VIOLATION_OVERLAY::ContrastRatio( COLOR4D::BLACK, COLOR4D::WHITE ), 21.0, 0.01 );

    // The green is not told from top copper by its color alone: under 3 to 1
    BOOST_CHECK_LT(
            DRC_VIOLATION_OVERLAY::ContrastRatio( COLOR4D( 0.0, 1.0, 0.0, 1.0 ), COLOR4D( 1.0, 0.0, 0.0, 1.0 ) ),
            DRC_VIOLATION_OVERLAY::MINIMUM_CONTRAST );

    // The pattern, in the canvas color on a black canvas, is about 15 to 1 against it
    BOOST_CHECK_GT( DRC_VIOLATION_OVERLAY::ContrastRatio( COLOR4D( 0.0, 1.0, 0.0, 1.0 ), COLOR4D::BLACK ), 14.0 );
}


/// Section 7: for each built-in theme, the pattern color against the DRC color is at least 3 to 1
BOOST_AUTO_TEST_CASE( PatternIsReadableInEveryBuiltInTheme )
{
    std::vector<COLOR_SETTINGS*> themes = COLOR_SETTINGS::CreateBuiltinColorSettings();

    BOOST_REQUIRE( !themes.empty() );

    for( COLOR_SETTINGS* theme : themes )
    {
        const COLOR4D drc = theme->GetColor( LAYER_DRC_ERROR ).WithAlpha( 1.0 );
        const COLOR4D background = theme->GetColor( LAYER_PCB_BACKGROUND );
        const COLOR4D pattern = DRC_VIOLATION_OVERLAY::PatternColor( drc, background );

        BOOST_TEST_MESSAGE( theme->GetFilename()
                            << ": DRC luminance " << DRC_VIOLATION_OVERLAY::RelativeLuminance( drc )
                            << ", background luminance " << DRC_VIOLATION_OVERLAY::RelativeLuminance( background )
                            << ", pattern contrast " << DRC_VIOLATION_OVERLAY::ContrastRatio( pattern, drc ) );

        BOOST_CHECK_MESSAGE( DRC_VIOLATION_OVERLAY::ContrastRatio( pattern, drc )
                                     >= DRC_VIOLATION_OVERLAY::MINIMUM_CONTRAST,
                             theme->GetFilename() << ": the pattern has under 3 to 1 against the DRC color" );

        delete theme;
    }
}


BOOST_AUTO_TEST_CASE( PatternUsesTheCanvasWhereItShows )
{
    const COLOR4D green( 0.0, 1.0, 0.0, 1.0 );

    // Black canvas: the canvas color itself
    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternColor( green, COLOR4D::BLACK ) == COLOR4D::BLACK );

    // White canvas: 1.37 to 1 against the green, so black is used instead
    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternColor( green, COLOR4D::WHITE ) == COLOR4D::BLACK );
}


BOOST_AUTO_TEST_CASE( LargeObjectsGetCirclesAndSmallOnesDots )
{
    using OVERLAY_PATTERN = DRC_VIOLATION_OVERLAY::PATTERN;

    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternFor( 40, 12 ) == OVERLAY_PATTERN::CIRCLES_WITH_CROSSES );
    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternFor( 12, 12 ) == OVERLAY_PATTERN::CIRCLES_WITH_CROSSES );
    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternFor( 400, 11.9 ) == OVERLAY_PATTERN::DOTS_AND_OUTLINE );
    BOOST_CHECK( DRC_VIOLATION_OVERLAY::PatternFor( 3, 3 ) == OVERLAY_PATTERN::DOTS_AND_OUTLINE );
}


BOOST_FIXTURE_TEST_CASE( GapTextIsTheRequiredValue, OVERLAY_FIXTURE )
{
    PCB_MARKER*               marker = addClearance();
    std::shared_ptr<DRC_ITEM> record = DRC_VIOLATION_INDEX::RecordOf( marker );

    BOOST_CHECK_EQUAL( *DRC_VIOLATION_OVERLAY::GapText( *record, EDA_UNITS::MILS ), wxS( "< 8mil" ) );
    BOOST_CHECK_EQUAL( *DRC_VIOLATION_OVERLAY::GapText( *record, EDA_UNITS::MM ), wxS( "< 0.2032mm" ) );

    // A maximum exceeded reads with the other sign
    record->SetMeasurement( DRC_MEASUREMENT( mil( 8 ), mil( 12 ) ) );
    BOOST_CHECK_EQUAL( *DRC_VIOLATION_OVERLAY::GapText( *record, EDA_UNITS::MILS ), wxS( "> 8mil" ) );

    // No measurement, a measurement that is not a length, or one object: no gap
    record->SetMeasurement( DRC_MEASUREMENT( 4.0, 2.0, EDA_DATA_TYPE::UNITLESS ) );
    BOOST_CHECK( !DRC_VIOLATION_OVERLAY::GapText( *record, EDA_UNITS::MILS ) );

    std::shared_ptr<DRC_ITEM> unary = DRC_ITEM::Create( DRCE_CLEARANCE );
    unary->SetItems( m_track );
    unary->SetMeasurement( DRC_MEASUREMENT( mil( 8 ), mil( 5 ) ) );
    BOOST_CHECK( !DRC_VIOLATION_OVERLAY::GapText( *unary, EDA_UNITS::MILS ) );

    BOOST_CHECK( !DRC_VIOLATION_OVERLAY::GapText( *DRC_ITEM::Create( DRCE_CLEARANCE ), EDA_UNITS::MILS ) );
}


BOOST_FIXTURE_TEST_CASE( OnlyTheObjectsOfViolationsAreViolators, OVERLAY_FIXTURE )
{
    DRC_VIOLATION_OVERLAY overlay;
    const COLOR4D         green( 0.0, 1.0, 0.0, 1.0 );

    // No markers: nothing is recolored
    BOOST_CHECK( overlay.Refresh( &m_board, true, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );
    BOOST_CHECK( overlay.Violators().empty() );

    // Nothing changed: nothing to redraw
    BOOST_CHECK( !overlay.Refresh( &m_board, true, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );

    PCB_MARKER* marker = addClearance();

    BOOST_CHECK( overlay.Refresh( &m_board, true, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );
    BOOST_CHECK_EQUAL( overlay.Violators().size(), 2u );
    BOOST_CHECK( overlay.Violators().contains( m_track->m_Uuid ) );
    BOOST_CHECK( overlay.Violators().contains( m_via->m_Uuid ) );
    BOOST_CHECK( !overlay.Violators().contains( m_bystander->m_Uuid ) );

    // A waived violation is not shown
    marker->SetExcluded( true );
    BOOST_CHECK( overlay.Refresh( &m_board, true, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );
    BOOST_CHECK( overlay.Violators().empty() );

    marker->SetExcluded( false );
    BOOST_CHECK( overlay.Refresh( &m_board, true, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );
    BOOST_CHECK_EQUAL( overlay.Violators().size(), 2u );

    // Hiding the DRC layer hides it
    BOOST_CHECK( overlay.Refresh( &m_board, false, EDA_UNITS::MILS, green, COLOR4D::BLACK ) );
    BOOST_CHECK( overlay.Violators().empty() );
}


BOOST_FIXTURE_TEST_CASE( AViolatingFootprintIsShownOnItsPads, OVERLAY_FIXTURE )
{
    FOOTPRINT* footprint = new FOOTPRINT( &m_board );
    PAD*       padOne = new PAD( footprint );
    PAD*       padTwo = new PAD( footprint );
    footprint->Add( padOne );
    footprint->Add( padTwo );
    m_board.Add( footprint );

    FOOTPRINT* bare = new FOOTPRINT( &m_board );
    m_board.Add( bare );

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_PTH_IN_COURTYARD );
    item->SetItems( footprint );
    m_board.Add( new PCB_MARKER( item, VECTOR2I() ) );

    std::shared_ptr<DRC_ITEM> bareItem = DRC_ITEM::Create( DRCE_PTH_IN_COURTYARD );
    bareItem->SetItems( bare );
    m_board.Add( new PCB_MARKER( bareItem, VECTOR2I() ) );

    DRC_VIOLATION_OVERLAY overlay;
    overlay.Refresh( &m_board, true, EDA_UNITS::MILS, COLOR4D( 0.0, 1.0, 0.0, 1.0 ), COLOR4D::BLACK );

    // The pads are recolored and patterned, the footprint itself (a box over its courtyard) is not
    BOOST_CHECK_EQUAL( overlay.Violators().size(), 2u );
    BOOST_CHECK( overlay.Violators().contains( padOne->m_Uuid ) );
    BOOST_CHECK( overlay.Violators().contains( padTwo->m_Uuid ) );
    BOOST_CHECK( !overlay.Violators().contains( footprint->m_Uuid ) );

    // A marker of a footprint that is shown has no glyph; one whose footprint shows nothing keeps its glyph
    BOOST_CHECK( overlay.ShownIds().contains( footprint->m_Uuid ) );
    BOOST_CHECK( !overlay.ShownIds().contains( bare->m_Uuid ) );
}


BOOST_FIXTURE_TEST_CASE( OnlyGeometricViolationsAreShownOnTheBoard, OVERLAY_FIXTURE )
{
    // A kind's codes, the board outline, zone, pad and via checks and the courtyard checks are geometry
    BOOST_CHECK( DRC_RULE_KINDS::IsGeometricViolation( DRCE_CLEARANCE ) );
    BOOST_CHECK( DRC_RULE_KINDS::IsGeometricViolation( DRCE_TRACK_WIDTH ) );
    BOOST_CHECK( DRC_RULE_KINDS::IsGeometricViolation( DRCE_COPPER_SLIVER ) );
    BOOST_CHECK( DRC_RULE_KINDS::IsGeometricViolation( DRCE_OVERLAPPING_FOOTPRINTS ) );

    // Library issues, parity and the footprint type and attribute checks are not
    BOOST_CHECK( !DRC_RULE_KINDS::IsGeometricViolation( DRCE_LIB_FOOTPRINT_ISSUES ) );
    BOOST_CHECK( !DRC_RULE_KINDS::IsGeometricViolation( DRCE_LIB_FOOTPRINT_MISMATCH ) );
    BOOST_CHECK( !DRC_RULE_KINDS::IsGeometricViolation( DRCE_FOOTPRINT_TYPE_MISMATCH ) );
    BOOST_CHECK( !DRC_RULE_KINDS::IsGeometricViolation( DRCE_SCHEMATIC_PARITY ) );
    BOOST_CHECK( !DRC_RULE_KINDS::IsGeometricViolation( DRCE_MISSING_FOOTPRINT ) );

    FOOTPRINT* footprint = new FOOTPRINT( &m_board );
    PAD*       pad = new PAD( footprint );
    footprint->Add( pad );
    m_board.Add( footprint );

    std::shared_ptr<DRC_ITEM> libraryIssue = DRC_ITEM::Create( DRCE_LIB_FOOTPRINT_ISSUES );
    libraryIssue->SetItems( footprint );
    m_board.Add( new PCB_MARKER( libraryIssue, VECTOR2I() ) );

    DRC_VIOLATION_OVERLAY overlay;
    overlay.Refresh( &m_board, true, EDA_UNITS::MILS, COLOR4D( 0.0, 1.0, 0.0, 1.0 ), COLOR4D::BLACK );

    // No recolor, no pattern, and the marker keeps its glyph
    BOOST_CHECK( overlay.Violators().empty() );
    BOOST_CHECK( overlay.ShownIds().empty() );
}


BOOST_FIXTURE_TEST_CASE( ViolatingObjectsAreDrawnInTheDrcColor, OVERLAY_FIXTURE )
{
    KIGFX::PCB_RENDER_SETTINGS settings;
    COLOR_SETTINGS             colors;

    for( int layer = 0; layer < LAYER_ID_COUNT; ++layer )
        colors.SetColor( layer, COLOR4D( 0.8, 0.2, 0.2, 1.0 ) );

    colors.SetColor( LAYER_DRC_ERROR, COLOR4D( 0.0, 1.0, 0.0, 0.8 ) );
    settings.LoadColors( &colors );

    const COLOR4D copper = settings.GetColor( m_track, F_Cu );
    BOOST_CHECK( copper == COLOR4D( 0.8, 0.2, 0.2, 1.0 ) );

    settings.SetDrcViolators( { m_track->m_Uuid }, { m_track->m_Uuid } );

    // The object is filled in the DRC color, opaque, and its neighbor is not
    BOOST_CHECK( settings.GetColor( m_track, F_Cu ) == COLOR4D( 0.0, 1.0, 0.0, 1.0 ) );
    BOOST_CHECK( settings.GetColor( m_bystander, F_Cu ) == copper );

    // A hole keeps its own color
    BOOST_CHECK( settings.GetColor( m_via, LAYER_VIA_HOLES ) != COLOR4D( 0.0, 1.0, 0.0, 1.0 ) );

    // Off, the object is its own color again
    settings.SetDrcOverlayEnabled( false );
    BOOST_CHECK( settings.GetColor( m_track, F_Cu ) == copper );
}


BOOST_AUTO_TEST_SUITE_END()

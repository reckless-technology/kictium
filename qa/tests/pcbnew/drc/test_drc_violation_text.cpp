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

#include <cmath>
#include <memory>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_item.h>
#include <drc/drc_violation_index.h>
#include <drc/drc_violation_text.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <netclass.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <project/net_settings.h>


namespace
{
int mil( double aValue )
{
    return static_cast<int>( std::lround( aValue * pcbIUScale.IU_PER_MILS ) );
}


/// A track on F.Cu from (1200, 3400) mil and a via at (1210, 3400) mil, on the nets GND and +5V
struct TEXT_FIXTURE
{
    TEXT_FIXTURE()
    {
        m_gnd = new NETINFO_ITEM( &m_board, wxS( "GND" ), 1 );
        m_five = new NETINFO_ITEM( &m_board, wxS( "+5V" ), 2 );
        m_board.Add( m_gnd );
        m_board.Add( m_five );

        m_track = new PCB_TRACK( &m_board );
        m_track->SetStart( VECTOR2I( mil( 1200 ), mil( 3400 ) ) );
        m_track->SetEnd( VECTOR2I( mil( 1200 ), mil( 3400 ) ) );
        m_track->SetLayer( F_Cu );
        m_track->SetNet( m_gnd );
        m_board.Add( m_track );

        m_via = new PCB_VIA( &m_board );
        m_via->SetPosition( VECTOR2I( mil( 1210 ), mil( 3400 ) ) );
        m_via->SetLayerPair( F_Cu, B_Cu );
        m_via->SetNet( m_five );
        m_board.Add( m_via );
    }

    PCB_MARKER* addMarker( const std::shared_ptr<DRC_ITEM>& aItem )
    {
        PCB_MARKER* marker = new PCB_MARKER( aItem, VECTOR2I() );
        m_board.Add( marker );
        return marker;
    }

    std::shared_ptr<DRC_ITEM> clearance( double aActualMils = 5, double aRequiredMils = 8 )
    {
        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
        item->SetItems( m_track, m_via );
        item->SetMeasurement( DRC_MEASUREMENT( mil( aRequiredMils ), mil( aActualMils ) ) );
        return item;
    }

    BOARD         m_board;
    NETINFO_ITEM* m_gnd;
    NETINFO_ITEM* m_five;
    PCB_TRACK*    m_track;
    PCB_VIA*      m_via;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DRCViolationText )


BOOST_AUTO_TEST_CASE( LengthsAreWrittenAsAltiumWritesThem )
{
    using namespace DRC_VIOLATION_TEXT;

    BOOST_CHECK_EQUAL( FormatLength( mil( 98.413 ), EDA_UNITS::MILS ), wxS( "98.413mil" ) );
    BOOST_CHECK_EQUAL( FormatLength( mil( 20 ), EDA_UNITS::MILS ), wxS( "20mil" ) );
    BOOST_CHECK_EQUAL( FormatLength( mil( 4196.85 ), EDA_UNITS::MILS ), wxS( "4196.85mil" ) );
    BOOST_CHECK_EQUAL( FormatLength( pcbIUScale.mmToIU( 1.12 ), EDA_UNITS::MM ), wxS( "1.12mm" ) );
    BOOST_CHECK_EQUAL( FormatLength( 0, EDA_UNITS::MM ), wxS( "0mm" ) );
    BOOST_CHECK_EQUAL( FormatLength( -mil( 5 ), EDA_UNITS::MILS ), wxS( "-5mil" ) );
    BOOST_CHECK_EQUAL( FormatPosition( VECTOR2I( mil( 6075 ), mil( 4196.85 ) ), EDA_UNITS::MILS ),
                       wxS( "(6075mil,4196.85mil)" ) );
    BOOST_CHECK_EQUAL( FormatPosition( VECTOR2I( mil( 1200 ), mil( 3400 ) ), EDA_UNITS::MILS, true ),
                       wxS( "(1200mil, 3400mil)" ) );
}


BOOST_AUTO_TEST_CASE( MeasurementsOfEveryType )
{
    using namespace DRC_VIOLATION_TEXT;

    BOOST_CHECK_EQUAL( FormatMeasurement( DRC_MEASUREMENT( mil( 8 ), mil( 5 ) ), EDA_UNITS::MILS ),
                       wxS( "(5mil < 8mil)" ) );

    // A maximum exceeded reads with the other sign
    BOOST_CHECK_EQUAL( FormatMeasurement( DRC_MEASUREMENT( mil( 10 ), mil( 12 ) ), EDA_UNITS::MILS ),
                       wxS( "(12mil > 10mil)" ) );

    BOOST_CHECK_EQUAL(
            FormatMeasurement( DRC_MEASUREMENT( pcbIUScale.mmToIU( 0.2 ), pcbIUScale.mmToIU( 0.127 ) ), EDA_UNITS::MM ),
            wxS( "(0.127mm < 0.2mm)" ) );

    BOOST_CHECK_EQUAL( FormatMeasurement( DRC_MEASUREMENT( EDA_ANGLE( 45.0, DEGREES_T ), EDA_ANGLE( 30.0, DEGREES_T ) ),
                                          EDA_UNITS::MM ),
                       wxString( wxS( "(30° < 45°)" ) ) );

    BOOST_CHECK_EQUAL( FormatMeasurement( DRC_MEASUREMENT( 4.0, 2.0, EDA_DATA_TYPE::UNITLESS ), EDA_UNITS::MM ),
                       wxS( "(2 < 4)" ) );

    double squareMil = pcbIUScale.IU_PER_MILS * pcbIUScale.IU_PER_MILS;
    BOOST_CHECK_EQUAL( FormatMeasurement( DRC_MEASUREMENT( 100 * squareMil, 25 * squareMil, EDA_DATA_TYPE::AREA ),
                                          EDA_UNITS::MILS ),
                       wxString( wxS( "(25mil² < 100mil²)" ) ) );
}


BOOST_FIXTURE_TEST_CASE( ClearanceHoverAndMessageTexts, TEXT_FIXTURE )
{
    std::shared_ptr<DRC_ITEM> violation = clearance();

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::HoverLine( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Clearance Constraint (5mil < 8mil) Between Track on F.Cu And Via on F.Cu - B.Cu" ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::MessageText( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Clearance Constraint: (5mil < 8mil) Between Track(1200mil,3400mil) on F.Cu And "
                            "Via(1210mil,3400mil) on F.Cu - B.Cu" ) );

    // The same violation in millimeters: 5 mil is 0.127 mm and 8 mil is 0.2032 mm
    BOOST_CHECK_EQUAL(
            DRC_VIOLATION_TEXT::HoverLine( *violation, m_board, EDA_UNITS::MM ),
            wxS( "Clearance Constraint (0.127mm < 0.2032mm) Between Track on F.Cu And Via on F.Cu - B.Cu" ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::ClassText( *violation ), wxS( "Clearance Constraint Violation" ) );

    DRC_VIOLATION_TEXT::OBJECT object = DRC_VIOLATION_TEXT::DescribeObject( m_track );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::ObjectDetailLine( object, EDA_UNITS::MILS ),
                       wxS( "Track on F.Cu, net GND, at (1200mil, 3400mil)" ) );

    object = DRC_VIOLATION_TEXT::DescribeObject( m_via );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::ObjectDetailLine( object, EDA_UNITS::MILS ),
                       wxS( "Via on F.Cu - B.Cu, net +5V, at (1210mil, 3400mil)" ) );
}


BOOST_FIXTURE_TEST_CASE( WidthTextsNameOneObject, TEXT_FIXTURE )
{
    std::shared_ptr<DRC_ITEM> violation = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    violation->SetItems( m_track );
    violation->SetMeasurement( DRC_MEASUREMENT( mil( 6 ), mil( 4 ) ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::HoverLine( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Width Constraint (4mil < 6mil) Track on F.Cu" ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::MessageText( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Width Constraint: (4mil < 6mil) Track(1200mil,3400mil) on F.Cu" ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::ClassText( *violation ), wxS( "Width Constraint Violation" ) );

    // A maximum exceeded
    violation->SetMeasurement( DRC_MEASUREMENT( mil( 6 ), mil( 9 ) ) );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::HoverLine( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Width Constraint (9mil > 6mil) Track on F.Cu" ) );

    // No measurement, no bracket
    violation->SetMeasurement( DRC_MEASUREMENT() );
    violation = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    violation->SetItems( m_track );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::HoverLine( *violation, m_board, EDA_UNITS::MILS ),
                       wxS( "Width Constraint Track on F.Cu" ) );
}


BOOST_FIXTURE_TEST_CASE( IndexMapsItemsToTheirMarkers, TEXT_FIXTURE )
{
    PCB_MARKER* first = addMarker( clearance() );
    PCB_MARKER* second = addMarker( clearance( 4, 8 ) );

    std::shared_ptr<DRC_ITEM> width = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    width->SetItems( m_track );
    PCB_MARKER* third = addMarker( width );

    PCB_MARKER* waived = addMarker( clearance( 1, 8 ) );
    waived->SetExcluded( true );

    DRC_VIOLATION_INDEX index( &m_board );

    BOOST_CHECK_EQUAL( index.Markers().size(), 3u );
    BOOST_CHECK_EQUAL( index.MarkersFor( m_track->m_Uuid ).size(), 3u );
    BOOST_CHECK_EQUAL( index.MarkersFor( m_via->m_Uuid ).size(), 2u );
    BOOST_CHECK( index.HasViolations( m_via->m_Uuid ) );
    BOOST_CHECK( !index.HasViolations( niluuid ) );
    BOOST_CHECK( index.MarkersFor( m_via->m_Uuid )[0] == first );
    BOOST_CHECK( index.MarkersFor( m_via->m_Uuid )[1] == second );
    BOOST_CHECK( index.MarkersFor( m_track->m_Uuid )[2] == third );

    DRC_VIOLATION_INDEX withWaived( &m_board, true );
    BOOST_CHECK_EQUAL( withWaived.Markers().size(), 4u );

    // Rebuilt when the markers change
    m_board.Delete( first );
    index.Rebuild( &m_board );
    BOOST_CHECK_EQUAL( index.Markers().size(), 2u );
    BOOST_CHECK_EQUAL( index.MarkersFor( m_via->m_Uuid ).size(), 1u );

    index.Rebuild( nullptr );
    BOOST_CHECK( index.Markers().empty() );
}


BOOST_FIXTURE_TEST_CASE( HoverListIsCutAtThirtyLines, TEXT_FIXTURE )
{
    for( int i = 0; i < 35; ++i )
        addMarker( clearance( 5, 8 ) );

    DRC_VIOLATION_INDEX index( &m_board );

    std::vector<wxString> lines = DRC_VIOLATION_TEXT::HoverLines( index, m_board, m_via->m_Uuid, EDA_UNITS::MILS );

    BOOST_REQUIRE_EQUAL( lines.size(), 31u );
    BOOST_CHECK( lines[0].StartsWith( wxS( "Clearance Constraint (5mil < 8mil)" ) ) );
    BOOST_CHECK_EQUAL( lines[30], wxS( "and 5 more" ) );

    // Under the limit there is no cut line
    lines = DRC_VIOLATION_TEXT::HoverLines( index, m_board, m_via->m_Uuid, EDA_UNITS::MILS, 35 );
    BOOST_CHECK_EQUAL( lines.size(), 35u );
    BOOST_CHECK( DRC_VIOLATION_TEXT::HoverLines( index, m_board, niluuid, EDA_UNITS::MILS ).empty() );
}


BOOST_AUTO_TEST_CASE( ClassTextOfACodeWithNoKind )
{
    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_MISSING_COURTYARD );

    BOOST_CHECK( DRC_VIOLATION_TEXT::ClassText( *item ).EndsWith( wxS( " Violation" ) ) );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::KindName( *item ), item->GetErrorText( true ) );
}


namespace
{
struct LINK_FIXTURE
{
    LINK_FIXTURE() :
            m_document( &m_board )
    {
        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        auto highVoltage = std::make_shared<NETCLASS>( wxS( "HV" ) );
        highVoltage->SetClearance( pcbIUScale.mmToIU( 0.5 ) );
        settings.m_NetSettings->SetNetclass( wxS( "HV" ), highVoltage );

        m_document.SetText( wxS( "(version 2)\n"
                                 "(rule \"Clearance_HV_Special\"\n"
                                 "\t(constraint clearance (min 0.3mm))\n"
                                 "\t(condition \"A.NetClass == 'HV'\"))\n" ) );
    }

    BOARD             m_board;
    DRC_RULE_DOCUMENT m_document;
};
} // namespace


BOOST_FIXTURE_TEST_CASE( IdentityResolvesToAViewRowAndSurvivesAReload, LINK_FIXTURE )
{
    auto resolve = [&]( DRC_RULE_IDENTITY::KIND aKind, const wxString& aName )
    {
        DRC_RULE_VIEW     view( &m_board, &m_document );
        DRC_RULE_IDENTITY identity;
        identity.m_kind = aKind;
        identity.m_name = aName;

        int row = DRC_VIOLATION_INDEX::ResolveRuleRow( identity, DRCE_CLEARANCE, view );
        return row < 0 ? nullptr : new DRC_RULE_ROW( view.Rows()[row] );
    };

    std::unique_ptr<DRC_RULE_ROW> custom(
            resolve( DRC_RULE_IDENTITY::KIND::CUSTOM_RULE, wxS( "Clearance_HV_Special" ) ) );
    BOOST_REQUIRE( custom );
    BOOST_CHECK( custom->m_source == DRC_RULE_ROW_SOURCE::DOCUMENT_RULE );
    BOOST_CHECK( custom->m_kind == DRC_RULE_KIND_ID::CLEARANCE );

    std::unique_ptr<DRC_RULE_ROW> netClass( resolve( DRC_RULE_IDENTITY::KIND::NET_CLASS, wxS( "HV" ) ) );
    BOOST_REQUIRE( netClass );
    BOOST_CHECK( netClass->m_source == DRC_RULE_ROW_SOURCE::NET_CLASS );
    BOOST_CHECK_EQUAL( netClass->m_netClassName, wxS( "HV" ) );

    std::unique_ptr<DRC_RULE_ROW> boardDefault( resolve( DRC_RULE_IDENTITY::KIND::BOARD_DEFAULT, wxEmptyString ) );
    BOOST_REQUIRE( boardDefault );
    BOOST_CHECK( boardDefault->m_source == DRC_RULE_ROW_SOURCE::BOARD_DEFAULT );

    BOOST_CHECK( !resolve( DRC_RULE_IDENTITY::KIND::NONE, wxEmptyString ) );
    BOOST_CHECK( !resolve( DRC_RULE_IDENTITY::KIND::CUSTOM_RULE, wxS( "Gone" ) ) );
    BOOST_CHECK( !resolve( DRC_RULE_IDENTITY::KIND::OTHER_IMPLICIT, wxS( "tuning" ) ) );

    // Reload the rules: the identity taken before still names the row
    m_document.SetText( wxS( "(version 2)\n"
                             "(rule \"Other\"\n\t(constraint clearance (min 0.1mm)))\n"
                             "(rule \"Clearance_HV_Special\"\n\t(constraint clearance (min 0.4mm)))\n" ) );

    custom.reset( resolve( DRC_RULE_IDENTITY::KIND::CUSTOM_RULE, wxS( "Clearance_HV_Special" ) ) );
    BOOST_REQUIRE( custom );
    BOOST_CHECK_EQUAL( custom->m_name, wxS( "Clearance_HV_Special" ) );
}


BOOST_AUTO_TEST_SUITE_END()

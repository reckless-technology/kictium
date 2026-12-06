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
 * Test the hover detail pieces that need no window (design 5.4 and 5.6): the heads-up display's violation lines, the
 * lines of the detail box, the label of a menu entry and the link a resolution report carries to a rule.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcbnew_utils/board_test_utils.h>

#include <cmath>
#include <memory>

#include <board.h>
#include <board_design_settings.h>
#include <footprint.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>

#include <drc/drc_engine.h>
#include <drc/drc_item.h>
#include <drc/drc_rule.h>
#include <drc/drc_violation_index.h>
#include <drc/drc_violation_text.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <reporter.h>
#include <settings/settings_manager.h>
#include <widgets/pcb_heads_up_model.h>


namespace
{
int mil( double aValue )
{
    return static_cast<int>( std::lround( aValue * pcbIUScale.IU_PER_MILS ) );
}


/// A track on F.Cu and a via beside it, both on the board, and the means of marking violations between them
struct HOVER_FIXTURE
{
    HOVER_FIXTURE()
    {
        m_gnd = new NETINFO_ITEM( &m_board, wxS( "GND" ), 1 );
        m_board.Add( m_gnd );

        m_track = new PCB_TRACK( &m_board );
        m_track->SetStart( VECTOR2I( mil( 1200 ), mil( 3400 ) ) );
        m_track->SetEnd( VECTOR2I( mil( 1300 ), mil( 3400 ) ) );
        m_track->SetLayer( F_Cu );
        m_track->SetNet( m_gnd );
        m_board.Add( m_track );

        m_via = new PCB_VIA( &m_board );
        m_via->SetPosition( VECTOR2I( mil( 1210 ), mil( 3400 ) ) );
        m_via->SetLayerPair( F_Cu, B_Cu );
        m_board.Add( m_via );
    }

    void addMarker( const std::shared_ptr<DRC_ITEM>& aItem ) { m_board.Add( new PCB_MARKER( aItem, VECTOR2I() ) ); }

    std::shared_ptr<DRC_ITEM> clearance( double aActualMils, double aRequiredMils )
    {
        std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
        item->SetItems( m_track, m_via );
        item->SetMeasurement( DRC_MEASUREMENT( mil( aRequiredMils ), mil( aActualMils ) ) );
        return item;
    }

    HEADS_UP_ITEM hovered( const BOARD_ITEM* aItem )
    {
        HEADS_UP_ITEM item;
        item.violationIds = DRC_VIOLATION_INDEX::IdsFor( aItem );
        return item;
    }

    BOARD         m_board;
    NETINFO_ITEM* m_gnd;
    PCB_TRACK*    m_track;
    PCB_VIA*      m_via;
};
} // namespace


BOOST_AUTO_TEST_SUITE( DRCHoverDetail )


BOOST_FIXTURE_TEST_CASE( ABinaryMinimumReadsBetweenTwoObjects, HOVER_FIXTURE )
{
    addMarker( clearance( 5, 8 ) );
    DRC_VIOLATION_INDEX index( &m_board );

    std::optional<std::vector<wxString>> lines =
            HeadsUpViolationLines( index, m_board, hovered( m_track ), EDA_UNITS::MILS );

    BOOST_REQUIRE( lines.has_value() );
    BOOST_REQUIRE_EQUAL( lines->size(), 1u );
    BOOST_CHECK_EQUAL( ( *lines )[0],
                       wxS( "Clearance Constraint (5mil < 8mil) Between Track on F.Cu And Via on F.Cu - B.Cu" ) );

    // In millimeters the same violation says its numbers in them
    lines = HeadsUpViolationLines( index, m_board, hovered( m_via ), EDA_UNITS::MM );
    BOOST_REQUIRE( lines.has_value() );
    BOOST_CHECK( ( *lines )[0].StartsWith( wxS( "Clearance Constraint (0.127mm < 0.2032mm) Between Track" ) ) );
}


BOOST_FIXTURE_TEST_CASE( AMaximumExceededReadsWithTheOtherSign, HOVER_FIXTURE )
{
    addMarker( clearance( 12, 10 ) );
    DRC_VIOLATION_INDEX index( &m_board );

    std::optional<std::vector<wxString>> lines =
            HeadsUpViolationLines( index, m_board, hovered( m_track ), EDA_UNITS::MILS );

    BOOST_REQUIRE( lines.has_value() );
    BOOST_CHECK( ( *lines )[0].Contains( wxS( "(12mil > 10mil)" ) ) );
}


BOOST_FIXTURE_TEST_CASE( AUnaryKindNamesOneObject, HOVER_FIXTURE )
{
    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_TRACK_WIDTH );
    item->SetItems( m_track );
    item->SetMeasurement( DRC_MEASUREMENT( mil( 6 ), mil( 4 ) ) );
    addMarker( item );

    DRC_VIOLATION_INDEX index( &m_board );

    std::optional<std::vector<wxString>> lines =
            HeadsUpViolationLines( index, m_board, hovered( m_track ), EDA_UNITS::MILS );

    BOOST_REQUIRE( lines.has_value() );
    BOOST_REQUIRE_EQUAL( lines->size(), 1u );
    BOOST_CHECK_EQUAL( ( *lines )[0], DRC_VIOLATION_TEXT::KindName( *item ) + wxS( " (4mil < 6mil) Track on F.Cu" ) );
    BOOST_CHECK( !( *lines )[0].Contains( wxS( "Between" ) ) );
    BOOST_CHECK( !HeadsUpViolationLines( index, m_board, hovered( m_via ), EDA_UNITS::MILS ).has_value() );
}


BOOST_FIXTURE_TEST_CASE( TheListIsCutAtThirtyLines, HOVER_FIXTURE )
{
    for( int i = 0; i < 34; ++i )
        addMarker( clearance( 5, 8 ) );

    DRC_VIOLATION_INDEX index( &m_board );

    std::optional<std::vector<wxString>> lines =
            HeadsUpViolationLines( index, m_board, hovered( m_track ), EDA_UNITS::MILS );

    BOOST_REQUIRE( lines.has_value() );
    BOOST_REQUIRE_EQUAL( lines->size(), 31u );
    BOOST_CHECK_EQUAL( lines->back(), wxS( "and 4 more" ) );

    // Exactly thirty is not cut
    index.Rebuild( nullptr );
    BOOST_CHECK( !HeadsUpViolationLines( index, m_board, hovered( m_track ), EDA_UNITS::MILS ).has_value() );
}


BOOST_FIXTURE_TEST_CASE( TheLinesComeAboveTheNetLineAndChangeNothingElse, HOVER_FIXTURE )
{
    HEADS_UP_STATE state;
    state.item.netName = wxS( "GND" );
    state.item.reference = wxS( "U1" );

    std::vector<HEADS_UP_LINE> without = BuildHeadsUpLines( state );

    state.violationLines = std::vector<wxString>{ wxS( "first violation" ), wxS( "second violation" ) };
    std::vector<HEADS_UP_LINE> with = BuildHeadsUpLines( state );

    BOOST_REQUIRE_EQUAL( with.size(), without.size() + 2 );

    const size_t netLine = without.size() - 1;
    BOOST_CHECK( without[netLine].text.StartsWith( wxS( "Net GND" ) ) );

    for( size_t i = 0; i < netLine; ++i )
        BOOST_CHECK_EQUAL( with[i].text, without[i].text );

    BOOST_CHECK_EQUAL( with[netLine].text, wxS( "first violation" ) );
    BOOST_CHECK_EQUAL( with[netLine + 1].text, wxS( "second violation" ) );
    BOOST_CHECK_EQUAL( with[netLine + 2].text, without[netLine].text );

    // A state that differs only in the lines is a different state, so the display repaints
    HEADS_UP_STATE other = state;
    other.violationLines.reset();
    BOOST_CHECK( !( other == state ) );
}


BOOST_FIXTURE_TEST_CASE( AFootprintViolationIsListedOnItsPads, HOVER_FIXTURE )
{
    FOOTPRINT* footprint = new FOOTPRINT( &m_board );
    PAD*       pad = new PAD( footprint );
    footprint->Add( pad );
    m_board.Add( footprint );

    std::shared_ptr<DRC_ITEM> item = DRC_ITEM::Create( DRCE_CLEARANCE );
    item->SetItems( footprint, m_track );
    item->SetMeasurement( DRC_MEASUREMENT( mil( 8 ), mil( 5 ) ) );
    addMarker( item );

    DRC_VIOLATION_INDEX index( &m_board );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_INDEX::IdsFor( pad ).size(), 2u );
    BOOST_CHECK_EQUAL( DRC_VIOLATION_INDEX::IdsFor( m_track ).size(), 1u );
    BOOST_CHECK_EQUAL( index.MarkersForItem( pad ).size(), 1u );

    // A violation that names both the pad's footprint and the track is listed once for each of them
    BOOST_CHECK_EQUAL( index.MarkersForItem( m_track ).size(), 1u );
}


BOOST_FIXTURE_TEST_CASE( TheDetailBoxHasTheRuleTheKindTheMeasurementAndTheObjects, HOVER_FIXTURE )
{
    DRC_RULE                  rule( wxS( "Clearance_HV" ) );
    std::shared_ptr<DRC_ITEM> item = clearance( 5, 8 );
    item->SetViolatingRule( &rule );

    std::vector<wxString> lines = DRC_VIOLATION_TEXT::DetailLines( *item, m_board, EDA_UNITS::MILS );

    BOOST_REQUIRE_EQUAL( lines.size(), 7u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Rule: Clearance_HV" ) );
    BOOST_CHECK_EQUAL( lines[1], wxS( "Kind: Clearance Constraint" ) );
    BOOST_CHECK_EQUAL( lines[2], wxS( "Measured: 5mil" ) );
    BOOST_CHECK_EQUAL( lines[3], wxS( "Required: >= 8mil" ) );
    BOOST_CHECK_EQUAL( lines[4], wxS( "Object 1: Track on F.Cu, net GND, at (1250mil, 3400mil)" ) );
    BOOST_CHECK( lines[5].StartsWith( wxS( "Object 2: Via on F.Cu - B.Cu, at (1210mil, 3400mil)" ) ) );
    BOOST_CHECK_EQUAL( lines[6], wxS( "Layers: F.Cu, F.Cu - B.Cu" ) );

    BOOST_CHECK_EQUAL( DRC_VIOLATION_TEXT::MenuLabel( *item, 3, EDA_UNITS::MILS ),
                       wxS( "Violation 3: Clearance Constraint (5mil < 8mil)" ) );

    // A violation no rule decided says so, and a maximum exceeded asks for at most
    std::shared_ptr<DRC_ITEM> bare = clearance( 12, 10 );
    lines = DRC_VIOLATION_TEXT::DetailLines( *bare, m_board, EDA_UNITS::MILS );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Rule: none" ) );
    BOOST_CHECK_EQUAL( lines[3], wxS( "Required: <= 10mil" ) );
}


BOOST_AUTO_TEST_CASE( ALinkRoundTripsAnyName )
{
    for( const wxString& name : { wxString( wxS( "Clearance_HV" ) ), wxString( wxS( "it's \"odd\", 100% %41" ) ),
                                  wxString::FromUTF8( "Abstand \xC2\xB5m" ), wxString() } )
    {
        DRC_RULE_LINK link;
        link.m_identity = { DRC_RULE_IDENTITY::KIND::CUSTOM_RULE, name };
        link.m_constraintType = CLEARANCE_CONSTRAINT;

        const wxString payload = link.Payload();

        // It sits in a quoted address of a report, so it holds none of the characters that would end one
        BOOST_CHECK( payload.find_first_of( wxS( "'\"<>& " ) ) == wxString::npos );

        std::optional<DRC_RULE_LINK> parsed = DRC_RULE_LINK::FromPayload( payload );

        BOOST_REQUIRE( parsed.has_value() );
        BOOST_CHECK( parsed->m_identity == link.m_identity );
        BOOST_CHECK_EQUAL( parsed->m_constraintType, static_cast<int>( CLEARANCE_CONSTRAINT ) );
    }

    // A non-ASCII name encodes byte for byte the same in every locale, so a saved report is portable
    DRC_RULE_LINK micro;
    micro.m_identity = { DRC_RULE_IDENTITY::KIND::CUSTOM_RULE, wxString::FromUTF8( "Abstand \xC2\xB5m" ) };
    micro.m_constraintType = CLEARANCE_CONSTRAINT;
    BOOST_CHECK( micro.Payload().EndsWith( wxS( "Abstand%20%C2%B5m" ) ) );

    BOOST_CHECK( !DRC_RULE_LINK::FromPayload( wxS( "nonsense" ) ).has_value() );
    BOOST_CHECK( !DRC_RULE_LINK::FromPayload( wxS( "99,1,x" ) ).has_value() );
}


BOOST_AUTO_TEST_CASE( AReportNamesARuleAsALinkAndALocalOverrideAsText )
{
    DRC_RULE rule( wxS( "Clearance_HV" ) );

    DRC_CONSTRAINT constraint( CLEARANCE_CONSTRAINT );
    constraint.SetParentRule( &rule );

    const wxString html = DRC_RULE_LINK::NameHtml( constraint );

    BOOST_CHECK( html.StartsWith( wxS( "<a href='$RULE: \"" ) ) );
    BOOST_CHECK( html.EndsWith( wxS( "</a>" ) ) && html.Contains( wxS( "Clearance_HV" ) ) );

    // The address says which rule: the same link, read back, names the rule and the kind of its constraint
    const size_t   open = html.find( wxS( "\"" ) );
    const size_t   close = html.find( wxS( "\"" ), open + 1 );
    const wxString payload = html.substr( open + 1, close - open - 1 );

    std::optional<DRC_RULE_LINK> link = DRC_RULE_LINK::FromPayload( payload );
    BOOST_REQUIRE( link.has_value() );

    DRC_RULE_REFERENCE reference = DRC_VIOLATION_INDEX::RuleReferenceOf( *link );
    BOOST_CHECK_EQUAL( reference.m_identity.m_name, wxS( "Clearance_HV" ) );
    BOOST_CHECK( reference.m_kind == DRC_RULE_KIND_ID::CLEARANCE );

    // A constraint no rule decided is plain text
    DRC_CONSTRAINT local( CLEARANCE_CONSTRAINT );
    local.SetName( wxS( "local override" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_LINK::NameHtml( local ), wxS( "local override" ) );
}


BOOST_AUTO_TEST_CASE( AResolutionReportLinksTheNetClassThatDecidedIt )
{
    SETTINGS_MANAGER       settingsManager;
    std::unique_ptr<BOARD> board;

    KI_TEST::LoadBoard( settingsManager, "connection_width_rules", board );

    BOARD_DESIGN_SETTINGS& bds = board->GetDesignSettings();

    PCB_TRACK* netA = nullptr;
    PCB_TRACK* netB = nullptr;

    for( PCB_TRACK* track : board->Tracks() )
    {
        if( track->GetNetname() == wxS( "net_1" ) )
            netA = track;
        else if( track->GetNetname() == wxS( "net_3" ) )
            netB = track;
    }

    BOOST_REQUIRE( netA && netB );
    BOOST_REQUIRE_NO_THROW( bds.m_DRCEngine->InitEngine( board->GetDesignRulesPath() ) );

    WX_STRING_REPORTER reporter;
    bds.m_DRCEngine->EvalRules( CLEARANCE_CONSTRAINT, netA, netB, F_Cu, &reporter );

    const wxString messages = reporter.GetMessages();
    const size_t   open = messages.find( wxS( "<a href='$RULE: \"" ) );

    BOOST_REQUIRE_MESSAGE( open != wxString::npos, messages );

    const size_t start = open + wxString( wxS( "<a href='$RULE: \"" ) ).length();
    const size_t end = messages.find( wxS( "\"" ), start );

    std::optional<DRC_RULE_LINK> link = DRC_RULE_LINK::FromPayload( messages.substr( start, end - start ) );

    BOOST_REQUIRE( link.has_value() );
    BOOST_CHECK( link->m_identity.m_kind == DRC_RULE_IDENTITY::KIND::NET_CLASS );
    BOOST_CHECK_EQUAL( link->m_constraintType, static_cast<int>( CLEARANCE_CONSTRAINT ) );
    BOOST_CHECK( DRC_VIOLATION_INDEX::RuleReferenceOf( *link ).m_kind == DRC_RULE_KIND_ID::CLEARANCE );
}


BOOST_FIXTURE_TEST_CASE( AViolationNamesTheRuleToOpen, HOVER_FIXTURE )
{
    std::shared_ptr<DRC_ITEM> item = clearance( 5, 8 );

    BOOST_CHECK( !DRC_VIOLATION_INDEX::RuleReferenceOf( *item ).has_value() );

    DRC_RULE netClassRule( wxS( "netclass 'HV'" ) );
    netClassRule.SetImplicitSource( DRC_IMPLICIT_SOURCE::NET_CLASS );
    netClassRule.m_ImplicitNetclass = wxS( "HV" );
    item->SetViolatingRule( &netClassRule );

    std::optional<DRC_RULE_REFERENCE> reference = DRC_VIOLATION_INDEX::RuleReferenceOf( *item );

    BOOST_REQUIRE( reference.has_value() );
    BOOST_CHECK_EQUAL( reference->m_identity.m_name, wxS( "HV" ) );
    BOOST_CHECK( reference->m_kind == DRC_RULE_KIND_ID::CLEARANCE );
}


BOOST_AUTO_TEST_SUITE_END()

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

#include <memory>

#include <board.h>
#include <board_design_settings.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_kinds.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <drc/rule_editor/drc_rule_wizard.h>
#include <netclass.h>
#include <project/net_settings.h>


namespace
{

const wxString THREE_RULES = wxS( "(version 2)\n"
                                  "(rule \"first\"\n"
                                  "\t(constraint clearance (min 0.3mm))\n"
                                  "\t(condition \"A.NetClass == 'HV'\"))\n"
                                  "(rule \"second\"\n"
                                  "\t(constraint clearance (min 0.4mm))\n"
                                  "\t(condition \"A.NetName == 'GND'\"))\n"
                                  "(rule \"third\"\n"
                                  "\t(constraint clearance (min 0.1mm)))\n" );


/// A board with a default class at 0.2 mm and three clearance rules, the last of which has priority 1
struct WIZARD_FIXTURE
{
    WIZARD_FIXTURE() :
            m_document( &m_board ),
            m_view( &m_board, &m_document )
    {
        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        settings.m_NetSettings->GetDefaultNetclass()->SetClearance( pcbIUScale.mmToIU( 0.2 ) );

        m_document.SetText( THREE_RULES );
        m_view.Rebuild();
    }

    /// The names of the clearance rows in priority order
    std::vector<wxString> clearanceNames()
    {
        m_view.Rebuild();

        std::vector<wxString> names;

        for( int row : m_view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE ) )
            names.push_back( m_view.Rows()[row].m_name );

        return names;
    }

    BOARD             m_board;
    DRC_RULE_DOCUMENT m_document;
    DRC_RULE_VIEW     m_view;
};


DRC_WIZARD_RULE makeRule( DRC_WIZARD_SCOPE_CHOICE aChoice )
{
    DRC_WIZARD_RULE rule;

    rule.m_kind = DRC_RULE_KIND_ID::CLEARANCE;
    rule.m_scopeChoice = aChoice;
    return rule;
}

} // namespace


BOOST_AUTO_TEST_SUITE( DRC_RULE_WIZARD_TESTS )


BOOST_AUTO_TEST_CASE( WholeBoardIsAllWithNoCondition )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), wxS( "" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildLayerSource( rule ), wxS( "" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildScopes( rule ).m_first.Text(), wxS( "All" ) );
}


BOOST_AUTO_TEST_CASE( OneNetIsANetNameTerm )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::ONE_NET );

    rule.m_net = wxS( "GND" );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), wxS( "A.NetName == 'GND'" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildLayerSource( rule ), wxS( "" ) );

    DRC_RULE_SCOPES scopes = DRC_RULE_WIZARD::BuildScopes( rule );

    BOOST_CHECK( scopes.m_first.Choice() == DRC_SCOPE_CHOICE::NET );
    BOOST_CHECK_EQUAL( scopes.m_first.Text(), wxS( "InNet('GND')" ) );
}


BOOST_AUTO_TEST_CASE( AFewNetsIsOneCustomTermOfAlternatives )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::FEW_NETS );

    rule.m_nets = { wxS( "GND" ), wxS( "+5V" ), wxS( "VCC" ) };

    wxString condition = DRC_RULE_WIZARD::BuildCondition( rule );

    BOOST_CHECK_EQUAL( condition, wxS( "(A.NetName == 'GND' || A.NetName == '+5V' || A.NetName == 'VCC')" ) );

    DRC_RULE_SCOPES scopes = DRC_RULE_WIZARD::BuildScopes( rule );

    BOOST_CHECK( scopes.m_first.Choice() == DRC_SCOPE_CHOICE::CUSTOM_QUERY );
    BOOST_CHECK( !scopes.m_isFullQuery );

    // The condition reads back as the same scope, so the editor shows what the wizard made
    BOOST_CHECK( DRC_RULE_SCOPES::Split( condition ) == scopes );

    // One net ticked is the plain net scope
    rule.m_nets = { wxS( "GND" ) };
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), wxS( "A.NetName == 'GND'" ) );
}


BOOST_AUTO_TEST_CASE( ANetOnALayerPutsTheLayerInTheLayerClause )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER );

    rule.m_net = wxS( "GND" );
    rule.m_layer = wxS( "F.Cu" );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), wxS( "A.NetName == 'GND'" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildLayerSource( rule ), wxS( "F.Cu" ) );

    DRC_RULE_SCOPES scopes = DRC_RULE_WIZARD::BuildScopes( rule );

    BOOST_CHECK( scopes.m_first.Choice() == DRC_SCOPE_CHOICE::NET_AND_LAYER );
    BOOST_CHECK_EQUAL( scopes.m_first.Text(), wxS( "InNet('GND') And OnLayer('F.Cu')" ) );
}


BOOST_AUTO_TEST_CASE( ANetInAComponentIsANetTermAndAFootprintTerm )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::NET_IN_COMPONENT );

    rule.m_net = wxS( "GND" );
    rule.m_component = wxS( "U1" );

    wxString condition = DRC_RULE_WIZARD::BuildCondition( rule );

    BOOST_CHECK_EQUAL( condition, wxS( "A.NetName == 'GND' && A.memberOfFootprint('U1')" ) );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildLayerSource( rule ), wxS( "" ) );
    BOOST_CHECK( DRC_RULE_SCOPES::Split( condition ) == DRC_RULE_WIZARD::BuildScopes( rule ) );
}


BOOST_AUTO_TEST_CASE( AdvancedKeepsTheQueryAndASplittableOneBecomesScopes )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::ADVANCED );

    rule.m_query = wxS( "  A.NetClass == 'HV'  " );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), wxS( "A.hasNetclass('HV')" ) );

    // A condition no scope can show is kept whole
    rule.m_query = wxS( "A.NetName == 'A' || A.NetName == 'B'" );

    DRC_RULE_SCOPES scopes = DRC_RULE_WIZARD::BuildScopes( rule );

    BOOST_CHECK( scopes.m_isFullQuery );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::BuildCondition( rule ), rule.m_query );
}


BOOST_AUTO_TEST_CASE( OnlyKindsWithAPageTakeARule )
{
    BOOST_CHECK( DRC_RULE_WIZARD::CanAdd( DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::CLEARANCE ) ) );
    BOOST_CHECK( !DRC_RULE_WIZARD::CanAdd( DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::SHORT_CIRCUIT ) ) );
    BOOST_CHECK( !DRC_RULE_WIZARD::CanAdd( DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::UNROUTED_NET ) ) );
}


BOOST_FIXTURE_TEST_CASE( NamesAreNumberedFromTheFirstFreeOne, WIZARD_FIXTURE )
{
    const DRC_RULE_KIND& kind = DRC_RULE_KINDS::Get( DRC_RULE_KIND_ID::CLEARANCE );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::UniqueName( m_document, kind ), wxS( "Clearance_1" ) );

    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    rule.m_name = DRC_RULE_WIZARD::UniqueName( m_document, kind );
    BOOST_REQUIRE_GE( DRC_RULE_WIZARD::Add( m_document, m_view, rule ), 0 );

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::UniqueName( m_document, kind ), wxS( "Clearance_2" ) );
}


BOOST_FIXTURE_TEST_CASE( PriorityOneIsLastInTheFile, WIZARD_FIXTURE )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    rule.m_name = wxS( "Mine" );
    rule.m_priority = 1;

    int index = DRC_RULE_WIZARD::Add( m_document, m_view, rule );

    BOOST_CHECK_EQUAL( index, 3 );
    BOOST_CHECK_EQUAL( m_document.Entries().back().ruleName, wxS( "Mine" ) );

    std::vector<wxString> expected = { wxS( "Mine" ), wxS( "third" ), wxS( "second" ), wxS( "first" ),
                                       wxS( "Clearance" ) };

    std::vector<wxString> names = clearanceNames();

    BOOST_CHECK_EQUAL_COLLECTIONS( names.begin(), names.end(), expected.begin(), expected.end() );
}


BOOST_FIXTURE_TEST_CASE( AMiddlePriorityLandsBetweenTheRulesItSeparates, WIZARD_FIXTURE )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    rule.m_name = wxS( "Mine" );
    rule.m_priority = 3;

    BOOST_REQUIRE_GE( DRC_RULE_WIZARD::Add( m_document, m_view, rule ), 0 );

    std::vector<wxString> names = clearanceNames();
    std::vector<wxString> expected = { wxS( "third" ), wxS( "second" ), wxS( "Mine" ), wxS( "first" ),
                                       wxS( "Clearance" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( names.begin(), names.end(), expected.begin(), expected.end() );

    // And the number the view gives it is the one asked for
    for( int row : m_view.RowsOfKind( DRC_RULE_KIND_ID::CLEARANCE ) )
    {
        if( m_view.Rows()[row].m_name == wxS( "Mine" ) )
            BOOST_CHECK_EQUAL( m_view.Rows()[row].m_priority, 3 );
    }
}


BOOST_FIXTURE_TEST_CASE( ThePriorityIsLimitedToTheRulesOfTheDocument, WIZARD_FIXTURE )
{
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::ClampPriority( m_view, DRC_RULE_KIND_ID::CLEARANCE, 0 ), 1 );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::ClampPriority( m_view, DRC_RULE_KIND_ID::CLEARANCE, 4 ), 4 );
    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::ClampPriority( m_view, DRC_RULE_KIND_ID::CLEARANCE, 40 ), 4 );

    // The lowest a rule of the document can rank is just above the default row
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    rule.m_name = wxS( "Mine" );
    rule.m_priority = 40;

    BOOST_REQUIRE_EQUAL( DRC_RULE_WIZARD::Add( m_document, m_view, rule ), 0 );

    std::vector<wxString> names = clearanceNames();
    std::vector<wxString> expected = { wxS( "third" ), wxS( "second" ), wxS( "first" ), wxS( "Mine" ),
                                       wxS( "Clearance" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( names.begin(), names.end(), expected.begin(), expected.end() );
}


BOOST_FIXTURE_TEST_CASE( TheRuleIsWrittenWithItsScopeAndTheBoardsDefaultValue, WIZARD_FIXTURE )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER );

    rule.m_name = wxS( "Power_Top" );
    rule.m_comment = wxS( "Keep the power away" );
    rule.m_net = wxS( "+5V" );
    rule.m_layer = wxS( "F.Cu" );

    int index = DRC_RULE_WIZARD::Add( m_document, m_view, rule );

    BOOST_REQUIRE_GE( index, 0 );

    wxString text = m_document.GetText();

    BOOST_CHECK( text.Contains( wxS( "(rule Power_Top" ) ) );
    BOOST_CHECK( text.Contains( wxS( "(layer \"F.Cu\")" ) ) );
    BOOST_CHECK( text.Contains( wxS( "A.NetName == '+5V'" ) ) );
    BOOST_CHECK( text.Contains( wxS( "Keep the power away" ) ) );

    // The editor reads it back as the scope the wizard meant
    BOARD             board;
    DRC_RULE_DOCUMENT reloaded( &board );

    reloaded.SetText( text );

    DRC_RULE_VIEW view( &board, &reloaded );

    bool isFound = false;

    for( const DRC_RULE_ROW& row : view.Rows() )
    {
        if( row.m_name != wxS( "Power_Top" ) )
            continue;

        isFound = true;
        BOOST_CHECK_EQUAL( row.m_firstScopeText, wxS( "InNet('+5V') And OnLayer('F.Cu')" ) );
        BOOST_CHECK_EQUAL( row.m_comment, wxS( "Keep the power away" ) );
        BOOST_CHECK_EQUAL( row.m_attributeSummary, wxS( "Clearance = 0.2mm" ) );
    }

    BOOST_CHECK( isFound );
}


BOOST_FIXTURE_TEST_CASE( AFixedKindTakesNoRule, WIZARD_FIXTURE )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::WHOLE_BOARD );

    rule.m_kind = DRC_RULE_KIND_ID::SHORT_CIRCUIT;

    BOOST_CHECK_EQUAL( DRC_RULE_WIZARD::Add( m_document, m_view, rule ), -1 );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 3u );
}


// A Polygon Connect Style rule is kept as text, and its scope is written into it: a rule for one net on one layer holds
// for that net on that layer, not for the whole board (#675)
BOOST_FIXTURE_TEST_CASE( APolygonConnectStyleRuleKeepsItsScope, WIZARD_FIXTURE )
{
    DRC_WIZARD_RULE rule = makeRule( DRC_WIZARD_SCOPE_CHOICE::NET_ON_LAYER );

    rule.m_kind = DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE;
    rule.m_name = wxS( "Ground_Top" );
    rule.m_net = wxS( "GND" );
    rule.m_layer = wxS( "F.Cu" );

    BOOST_REQUIRE_GE( DRC_RULE_WIZARD::Add( m_document, m_view, rule ), 0 );

    const wxString text = m_document.GetText();
    const size_t   start = text.Find( wxS( "(rule \"Ground_Top\"" ) );

    BOOST_REQUIRE( start != wxString::npos );

    const wxString ruleText = text.Mid( start );

    BOOST_CHECK( ruleText.Contains( wxS( "(constraint zone_connection thermal_reliefs)" ) ) );
    BOOST_CHECK( ruleText.Contains( wxS( "(layer \"F.Cu\")" ) ) );
    BOOST_CHECK( ruleText.Contains( wxS( "(condition \"A.NetName == 'GND'\")" ) ) );

    // The editor reads it back as the same scope
    BOARD             board;
    DRC_RULE_DOCUMENT reloaded( &board );

    reloaded.SetText( text );

    DRC_RULE_VIEW view( &board, &reloaded );
    bool          isFound = false;

    for( const DRC_RULE_ROW& row : view.Rows() )
    {
        if( row.m_name != wxS( "Ground_Top" ) )
            continue;

        isFound = true;
        BOOST_CHECK( row.m_kind == DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE );
        BOOST_CHECK_EQUAL( row.m_firstScopeText, wxS( "InNet('GND') And OnLayer('F.Cu')" ) );
    }

    BOOST_CHECK( isFound );
}


BOOST_AUTO_TEST_SUITE_END()

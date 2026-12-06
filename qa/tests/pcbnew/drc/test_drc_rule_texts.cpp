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
#include <drc/rule_editor/drc_polygon_connect.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_texts.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <netclass.h>
#include <project/net_settings.h>


namespace
{

/// A rule as the Altium importer writes a plane connect style, with a layer clause and a condition
const wxString IMPORTED_CONNECT = wxS( "(constraint zone_connection thermal_reliefs)\n"
                                       "(constraint thermal_relief_gap (min 0.508mm))\n"
                                       "(constraint thermal_spoke_width (opt 0.254mm))\n"
                                       "(layer \"In1.Cu\")\n"
                                       "(condition \"A.NetName == 'GND'\")" );

const wxString CONNECT_RULES = wxS( "(version 2)\n"
                                    "(rule \"connect_gnd\"\n"
                                    "\t(constraint zone_connection solid)\n"
                                    "\t(constraint thermal_relief_gap (min 0.4mm))\n"
                                    "\t(condition \"A.NetName == 'GND'\"))\n"
                                    "(rule \"clear\"\n"
                                    "\t(constraint clearance (min 0.3mm)))\n" );


struct TEXT_FIXTURE
{
    TEXT_FIXTURE() :
            m_document( &m_board )
    {
        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        m_document.SetText( CONNECT_RULES );
    }

    BOARD             m_board;
    DRC_RULE_DOCUMENT m_document;
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRC_RULE_TEXTS_TESTS )


BOOST_AUTO_TEST_CASE( PolygonConnectReadsTheFourValues )
{
    wxString body = IMPORTED_CONNECT + wxS( "\n(constraint min_resolved_spokes (min 3))" );

    DRC_POLYGON_CONNECT values = DRC_POLYGON_CONNECT::Read( body );

    BOOST_REQUIRE( values.m_style );
    BOOST_CHECK_EQUAL( *values.m_style, wxS( "thermal_reliefs" ) );
    BOOST_REQUIRE( values.m_reliefGap );
    BOOST_CHECK_EQUAL( *values.m_reliefGap, pcbIUScale.mmToIU( 0.508 ) );
    BOOST_REQUIRE( values.m_spokeWidth );
    BOOST_CHECK_EQUAL( *values.m_spokeWidth, pcbIUScale.mmToIU( 0.254 ) );
    BOOST_REQUIRE( values.m_minimumSpokes );
    BOOST_CHECK_EQUAL( *values.m_minimumSpokes, 3 );
}


BOOST_AUTO_TEST_CASE( PolygonConnectRoundTripKeepsTheRestOfTheRule )
{
    // Writing what was read changes nothing at all
    DRC_POLYGON_CONNECT values = DRC_POLYGON_CONNECT::Read( IMPORTED_CONNECT );

    BOOST_CHECK_EQUAL( DRC_POLYGON_CONNECT::Write( IMPORTED_CONNECT, values ), IMPORTED_CONNECT );

    // A changed value is changed in place, with its word and everything else kept
    values.m_reliefGap = pcbIUScale.mmToIU( 0.6 );
    values.m_spokeWidth = pcbIUScale.mmToIU( 0.3 );
    values.m_style = wxString( DRC_POLYGON_CONNECT::STYLE_SOLID );

    wxString written = DRC_POLYGON_CONNECT::Write( IMPORTED_CONNECT, values );

    BOOST_CHECK( written.Contains( wxS( "(constraint zone_connection solid)" ) ) );
    BOOST_CHECK( written.Contains( wxS( "(constraint thermal_relief_gap (min 0.6mm))" ) ) );
    BOOST_CHECK( written.Contains( wxS( "(constraint thermal_spoke_width (opt 0.3mm))" ) ) );
    BOOST_CHECK( written.Contains( wxS( "(layer \"In1.Cu\")" ) ) );
    BOOST_CHECK( written.Contains( wxS( "(condition \"A.NetName == 'GND'\")" ) ) );
    BOOST_CHECK( DRC_POLYGON_CONNECT::Read( written ) == values );
}


BOOST_AUTO_TEST_CASE( PolygonConnectAddsAndRemovesClauses )
{
    DRC_POLYGON_CONNECT values;

    values.m_minimumSpokes = 2;

    wxString body = DRC_POLYGON_CONNECT::Write( wxS( "(layer \"In1.Cu\")" ), values );

    BOOST_CHECK_EQUAL( body, wxS( "(layer \"In1.Cu\")\n(constraint min_resolved_spokes (min 2))" ) );

    // An empty value takes its clause out, and the line with it
    BOOST_CHECK_EQUAL( DRC_POLYGON_CONNECT::Write( body, DRC_POLYGON_CONNECT() ), wxS( "(layer \"In1.Cu\")" ) );

    // The default body of a new rule reads back as the values it was made from
    DRC_POLYGON_CONNECT defaults = DRC_POLYGON_CONNECT::Read( DRC_POLYGON_CONNECT::DefaultBody() );

    BOOST_CHECK( defaults.m_style && *defaults.m_style == wxS( "thermal_reliefs" ) );
    BOOST_CHECK( defaults.m_reliefGap && defaults.m_spokeWidth );
}


BOOST_AUTO_TEST_CASE( PolygonConnectIsOnlyForRulesOfItsOwnConstraints )
{
    BOOST_CHECK( DRC_POLYGON_CONNECT::IsConnectBody( IMPORTED_CONNECT ) );
    BOOST_CHECK( !DRC_POLYGON_CONNECT::IsConnectBody( wxS( "(constraint clearance (min 0.2mm))" ) ) );
    BOOST_CHECK( !DRC_POLYGON_CONNECT::IsConnectBody( IMPORTED_CONNECT + wxS( "\n(constraint clearance (min 1mm))" ) ) );
    BOOST_CHECK( !DRC_POLYGON_CONNECT::IsConnectBody( wxS( "(layer \"F.Cu\")" ) ) );
}


BOOST_FIXTURE_TEST_CASE( ReportIsTheTableAsText, TEXT_FIXTURE )
{
    DRC_RULE_VIEW view( &m_board, &m_document );

    std::vector<int> rows = view.RowsOfKind( DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE );

    BOOST_REQUIRE( !rows.empty() );

    wxString report = DRC_RULE_TEXTS::Report( view, m_document, wxS( "Polygon Connect Style" ), rows );

    wxArrayString lines = wxSplit( report, '\n', '\0' );

    BOOST_REQUIRE_GE( lines.size(), 3u );
    BOOST_CHECK_EQUAL( lines[0], wxS( "Polygon Connect Style" ) );
    BOOST_CHECK( lines[1].StartsWith( wxS( "Name" ) ) );
    BOOST_CHECK( lines[1].Contains( wxS( "Priority" ) ) );
    BOOST_CHECK( lines[1].EndsWith( wxS( "Attributes" ) ) );
    BOOST_CHECK( lines[2].StartsWith( wxS( "connect_gnd" ) ) );
    BOOST_CHECK( lines[2].Contains( wxS( "InNet('GND')" ) ) );
    BOOST_CHECK( lines[2].Contains( wxS( "Yes" ) ) );
    BOOST_CHECK( lines[2].Contains( wxS( "Plane" ) ) );

    // The columns line up: the second column starts at the same place on every line
    size_t priorityColumn = lines[1].Find( wxS( "Priority" ) );

    BOOST_CHECK( lines[2][priorityColumn] == '1' );

    // A rule of another kind is not in the table
    BOOST_CHECK( !report.Contains( wxS( "clear" ) ) );
}


BOOST_FIXTURE_TEST_CASE( ReportShowsADisabledRule, TEXT_FIXTURE )
{
    m_document.SetEnabled( 0, false );

    DRC_RULE_VIEW view( &m_board, &m_document );

    wxString report = DRC_RULE_TEXTS::Report( view, m_document, wxS( "Polygon Connect Style" ),
                                              view.RowsOfKind( DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE ) );

    BOOST_CHECK( report.Contains( wxS( "No" ) ) );
}


BOOST_FIXTURE_TEST_CASE( RulesTextRoundTripsThroughTheDocument, TEXT_FIXTURE )
{
    wxString text = m_document.GetText();

    // Unchanged text gives the same document back
    wxString error;

    BOOST_CHECK( DRC_RULE_TEXTS::Apply( m_document, text, &error ) );
    BOOST_CHECK_EQUAL( m_document.GetText(), text );

    // An edit lands in the rules the editor lists
    wxString edited = text;

    edited.Replace( wxS( "(min 0.4mm)" ), wxS( "(min 0.45mm)" ) );
    BOOST_REQUIRE( DRC_RULE_TEXTS::Apply( m_document, edited, &error ) );
    BOOST_CHECK_EQUAL( m_document.GetText(), edited );
    BOOST_CHECK( !m_document.HasUnparsedText() );

    DRC_RULE_VIEW view( &m_board, &m_document );
    std::vector<int> rows = view.RowsOfKind( DRC_RULE_KIND_ID::POLYGON_CONNECT_STYLE );

    BOOST_REQUIRE( !rows.empty() );
    BOOST_CHECK( view.Rows()[rows[0]].m_attributeSummary.Contains( wxS( "0.45mm" ) ) );

    // A rule added in the text is a rule of the document
    wxString added = edited + wxS( "(rule \"extra\"\n\t(constraint hole_size (min 0.2mm)))\n" );

    BOOST_REQUIRE( DRC_RULE_TEXTS::Apply( m_document, added, &error ) );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 3u );
}


BOOST_FIXTURE_TEST_CASE( RulesTextParseErrorIsShownAndNothingChanges, TEXT_FIXTURE )
{
    wxString before = m_document.GetText();
    wxString error;

    BOOST_CHECK( !DRC_RULE_TEXTS::Apply( m_document, before + wxS( "(rule \"broken\" (constraint nonsense))\n" ),
                                         &error ) );
    BOOST_CHECK( !error.IsEmpty() );
    BOOST_TEST_MESSAGE( error );

    // The document is as it was, still parsed
    BOOST_CHECK_EQUAL( m_document.GetText(), before );
    BOOST_CHECK( !m_document.HasUnparsedText() );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 2u );

    // Unbalanced parentheses
    BOOST_CHECK( !DRC_RULE_TEXTS::CheckSyntax( wxS( "(version 2)\n(rule \"x\" (constraint clearance (min 1mm))" ) )
                          .IsEmpty() );
    BOOST_CHECK( DRC_RULE_TEXTS::CheckSyntax( before ).IsEmpty() );
}


BOOST_AUTO_TEST_SUITE_END()

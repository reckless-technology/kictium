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

#include <drc/drc_rule.h>
#include <drc/drc_rule_parser.h>
#include <drc/rule_editor/drc_rule_texts.h>
#include <drc/rule_editor/drc_rules_parse.h>
#include <ki_exception.h>

// The one way the rules editor parses rules text (#874): the version line added when the text has none, and the
// parser's problem returned rather than thrown.

namespace
{
const wxString CLEARANCE_RULE = wxS( "(rule \"wide\"\n  (constraint clearance (min 0.5mm)))\n" );

// Syntax errors, each on the rule's second or third line
const std::vector<wxString> BROKEN_RULES = {
    wxS( "(rule \"open\"\n  (constraint clearance (min 0.5mm))\n" ),
    wxS( "(rule \"kind\"\n  (constraint nonsense (min 0.5mm)))\n" ),
    wxS( "(rule \"number\"\n  (constraint clearance (min abc)))\n" ),
    wxS( "(rule \"layer\"\n  (layer Nowhere)\n  (constraint clearance (min 0.5mm)))\n" ),
};
} // namespace


BOOST_AUTO_TEST_SUITE( DrcRulesParse )


// The wording, line and column the Rules Text dialog shows, as CheckSyntax gave them before #874 (the same text
// came from the old CheckSyntax and from ParseDrcRulesText, side by side, for each of BROKEN_RULES)
BOOST_AUTO_TEST_CASE( TheProblemKeepsItsWordingLineAndColumn )
{
    const std::vector<wxString> expected = {
        wxS( "ERROR: Missing ')'. in 'Rules Text', line 4, offset 1." ),
        wxS( "ERROR: Unrecognized item 'nonsense'. Expected assertion, clearance, hole_clearance, edge_clearance, "
             "physical_clearance, physical_hole_clearance, courtyard_clearance, silk_clearance, hole_size, "
             "hole_to_hole, track_width, track_angle, track_segment_length, annular_width, disallow, zone_connection, "
             "thermal_relief_gap, thermal_spoke_width, min_resolved_spokes, microvia_stack_depth, hole_aspect_ratio, "
             "solder_mask_expansion, solder_mask_sliver, solder_paste_abs_margin, solder_paste_rel_margin, length, "
             "line_width, net_chain_length, skew, via_count, via_dangling, via_diameter, diff_pair_gap, "
             "diff_pair_uncoupled or bridged_mask. in 'Rules Text', line 3, offset 15." ),
        wxS( "ERROR: Unrecognized item 'abc' in 'Rules Text', line 3, offset 64." ),
        wxS( "ERROR: Unrecognized layer 'Nowhere'. in 'Rules Text', line 3, offset 10." ),
    };

    BOOST_REQUIRE_EQUAL( expected.size(), BROKEN_RULES.size() );

    for( size_t ii = 0; ii < BROKEN_RULES.size(); ++ii )
    {
        BOOST_TEST_CONTEXT( BROKEN_RULES[ii] )
        {
            DRC_RULES_PARSE_RESULT parsed = ParseDrcRulesText( BROKEN_RULES[ii], wxS( "Rules Text" ) );

            BOOST_CHECK( !parsed.isParsed );
            BOOST_CHECK( parsed.rules.empty() );
            BOOST_CHECK_EQUAL( parsed.problem, expected[ii] );
            BOOST_CHECK_EQUAL( DRC_RULE_TEXTS::CheckSyntax( BROKEN_RULES[ii] ), expected[ii] );
        }
    }
}


BOOST_AUTO_TEST_CASE( NothingIsThrown )
{
    for( const wxString& text : { wxString( wxS( "(((" ) ), wxString( wxS( ")" ) ), wxString( wxS( "(rule" ) ),
                                  wxString( wxS( "(version)" ) ), wxString( wxS( "garbage" ) ) } )
    {
        BOOST_TEST_CONTEXT( text )
        {
            DRC_RULES_PARSE_RESULT parsed;
            BOOST_CHECK_NO_THROW( parsed = ParseDrcRulesText( text, wxS( "Test" ) ) );
            BOOST_CHECK( !parsed.isParsed );
            BOOST_CHECK( !parsed.problem.IsEmpty() );
        }
    }

    // An empty text holds no rules, and that is no error
    DRC_RULES_PARSE_RESULT empty = ParseDrcRulesText( wxEmptyString, wxS( "Test" ) );
    BOOST_CHECK( empty.isParsed );
    BOOST_CHECK( empty.rules.empty() );
}


BOOST_AUTO_TEST_CASE( AVersionLineIsAddedOnlyWhenTheTextHasNone )
{
    DRC_RULES_PARSE_RESULT bare = ParseDrcRulesText( CLEARANCE_RULE, wxS( "Test" ) );
    BOOST_REQUIRE( bare.isParsed );
    BOOST_REQUIRE_EQUAL( bare.rules.size(), 1u );
    BOOST_CHECK_EQUAL( bare.rules[0]->m_Name, wxString( wxS( "wide" ) ) );

    // The first expression, past whitespace and comment lines, is the version line
    BOOST_CHECK( !HasDrcRulesVersionLine( CLEARANCE_RULE ) );
    BOOST_CHECK( HasDrcRulesVersionLine( wxS( "(version 1)\n" ) + CLEARANCE_RULE ) );
    BOOST_CHECK( HasDrcRulesVersionLine( wxS( "\n  # rules\n\t( version 2 )\n" ) + CLEARANCE_RULE ) );
    BOOST_CHECK( HasDrcRulesVersionLine( wxS( "(version\n2)" ) ) );
    BOOST_CHECK( !HasDrcRulesVersionLine( wxS( "(versioned 2)" ) ) );
    BOOST_CHECK( !HasDrcRulesVersionLine( wxEmptyString ) );

    // A text with its own version line is given no second: an unknown constraint on its third line is reported on
    // line 3, where with a version line added it would be line 4
    DRC_RULES_PARSE_RESULT own = ParseDrcRulesText(
            wxS( "(version 2)\n(rule \"kind\"\n  (constraint nonsense (min 0.5mm)))\n" ), wxS( "Rules Text" ) );
    BOOST_CHECK( !own.isParsed );
    BOOST_CHECK_MESSAGE( own.problem.Contains( wxS( "line 3," ) ), own.problem );

    DRC_RULES_PARSE_RESULT added =
            ParseDrcRulesText( wxS( "(rule \"kind\"\n\n  (constraint nonsense (min 0.5mm)))\n" ), wxS( "Rules Text" ) );
    BOOST_CHECK_MESSAGE( added.problem.Contains( wxS( "line 4," ) ), added.problem );
}


// "version" in a condition string or in a comment is not a version line (#874): the old check looked for the
// substring "(version" anywhere, and so gave such a text no version line and failed it
BOOST_AUTO_TEST_CASE( VersionInAStringOrACommentIsNoVersionLine )
{
    const wxString inCondition = wxS( "(rule \"named\"\n  (condition \"A.NetName == '(version 3)'\")\n"
                                      "  (constraint clearance (min 0.5mm)))\n" );
    const wxString inComment = wxS( "# (version 3) was the old file's\n" ) + CLEARANCE_RULE;

    BOOST_CHECK( !HasDrcRulesVersionLine( inCondition ) );
    BOOST_CHECK( !HasDrcRulesVersionLine( inComment ) );

    DRC_RULES_PARSE_RESULT condition = ParseDrcRulesText( inCondition, wxS( "Test" ) );
    BOOST_CHECK_MESSAGE( condition.isParsed, condition.problem );
    BOOST_CHECK_EQUAL( condition.rules.size(), 1u );
    BOOST_CHECK( DRC_RULE_TEXTS::CheckSyntax( inCondition ).IsEmpty() );

    // As the old check left it, with no version line, the same text does not parse
    std::vector<std::shared_ptr<DRC_RULE>> rules;
    DRC_RULES_PARSER                       parser( inCondition, wxS( "Test" ) );
    BOOST_CHECK_THROW( parser.Parse( rules, nullptr ), IO_ERROR );

    DRC_RULES_PARSE_RESULT comment = ParseDrcRulesText( inComment, wxS( "Test" ) );
    BOOST_CHECK_MESSAGE( comment.isParsed, comment.problem );
    BOOST_CHECK_EQUAL( comment.rules.size(), 1u );
}


// The number only tells a file too recent for the parser: versions 1 and 2 give the same rules, which is why
// MinimumOf's "(version 1)" could become the one version line
BOOST_AUTO_TEST_CASE( VersionsOneAndTwoGiveTheSameRules )
{
    DRC_RULES_PARSE_RESULT one = ParseDrcRulesText( wxS( "(version 1)\n" ) + CLEARANCE_RULE, wxS( "Test" ) );
    DRC_RULES_PARSE_RESULT two = ParseDrcRulesText( wxS( "(version 2)\n" ) + CLEARANCE_RULE, wxS( "Test" ) );

    BOOST_REQUIRE( one.isParsed && two.isParsed );
    BOOST_REQUIRE_EQUAL( one.rules.size(), 1u );
    BOOST_REQUIRE_EQUAL( two.rules.size(), 1u );
    BOOST_CHECK_EQUAL( one.rules[0]->m_Name, two.rules[0]->m_Name );
    BOOST_REQUIRE_EQUAL( one.rules[0]->m_Constraints.size(), 1u );
    BOOST_REQUIRE_EQUAL( two.rules[0]->m_Constraints.size(), 1u );
    BOOST_CHECK_EQUAL( one.rules[0]->m_Constraints[0].m_Type, two.rules[0]->m_Constraints[0].m_Type );
    BOOST_CHECK_EQUAL( one.rules[0]->m_Constraints[0].m_Value.Min(), two.rules[0]->m_Constraints[0].m_Value.Min() );
    BOOST_CHECK_EQUAL( one.rules[0]->m_Constraints[0].m_Value.Min(), 500000 );

    // Two version lines, as the old unconditional prepend made of a text with its own, were accepted too
    DRC_RULES_PARSE_RESULT twice =
            ParseDrcRulesText( wxS( "(version 2)\n(version 2)\n" ) + CLEARANCE_RULE, wxS( "Test" ) );
    BOOST_CHECK_MESSAGE( twice.isParsed, twice.problem );
    BOOST_CHECK_EQUAL( twice.rules.size(), 1u );
}


BOOST_AUTO_TEST_SUITE_END()

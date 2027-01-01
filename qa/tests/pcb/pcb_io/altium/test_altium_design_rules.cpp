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
 * @file test_altium_design_rules.cpp
 * Translation of Altium design rules into KiCad custom rules.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>
#include <pcb_utils/board_file_utils.h>

#include <pcb/pcb_io/altium/altium_design_rules.h>
#include <pcb/pcb_io/altium/altium_parser_pcb.h>
#include <pcb/pcb_io/altium/pcb_io_altium_designer.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_parser.h>
#include <reporter.h>


namespace
{

using PROPS = std::map<wxString, wxString>;


ARULE6 rule( const wxString& aKind, const wxString& aName, int aPriority, const wxString& aScope1,
             const wxString& aScope2, PROPS aExtra = {} )
{
    PROPS props = { { wxT( "RULEKIND" ), aKind },
                    { wxT( "NAME" ), aName },
                    { wxT( "PRIORITY" ), wxString::Format( wxT( "%d" ), aPriority ) },
                    { wxT( "ENABLED" ), wxT( "TRUE" ) },
                    { wxT( "SCOPE1EXPRESSION" ), aScope1 },
                    { wxT( "SCOPE2EXPRESSION" ), aScope2 } };

    for( const auto& [key, value] : aExtra )
        props[key] = value;

    return ARULE6( props );
}


ACLASS6 altiumClass( int aKind, const wxString& aName, const std::vector<wxString>& aMembers, bool aSuperClass = false )
{
    PROPS props = { { wxT( "KIND" ), wxString::Format( wxT( "%d" ), aKind ) },
                    { wxT( "NAME" ), aName },
                    { wxT( "SUPERCLASS" ), aSuperClass ? wxT( "TRUE" ) : wxT( "FALSE" ) } };

    for( size_t i = 0; i < aMembers.size(); i++ )
        props[wxString::Format( wxT( "M%zu" ), i )] = aMembers[i];

    return ACLASS6( props );
}


ALTIUM_RULES_BOARD_CONTEXT board()
{
    ALTIUM_RULES_BOARD_CONTEXT context;
    context.m_NetNames = { wxT( "GND" ), wxT( "+15V" ), wxT( "SIG" ) };
    context.m_References = { wxT( "R1" ), wxT( "SP1" ), wxT( "U1" ) };
    context.m_FootprintNames = { wxT( "SOIC8" ) };
    context.m_CopperLayers = { { wxT( "F.Cu" ), LT_SIGNAL },
                               { wxT( "In1.Cu" ), LT_POWER },
                               { wxT( "B.Cu" ), LT_SIGNAL } };
    return context;
}


wxString statusOf( const ALTIUM_DESIGN_RULES& aRules, const wxString& aName )
{
    for( const ALTIUM_RULE_OUTCOME& outcome : aRules.GetOutcomes() )
    {
        if( outcome.m_Name == aName )
            return outcome.m_Status;
    }

    return wxEmptyString;
}


/// The rule file must be one KiCad itself accepts
void checkParses( const wxString& aText )
{
    DRC_RULES_PARSER                       parser( aText, wxS( "altium rules" ) );
    WX_STRING_REPORTER                     reporter;
    std::vector<std::shared_ptr<DRC_RULE>> rules;

    BOOST_CHECK_NO_THROW( parser.Parse( rules, &reporter ) );
    BOOST_CHECK_MESSAGE( !reporter.HasMessageOfSeverity( RPT_SEVERITY_ERROR ),
                         "rules must parse cleanly: " << reporter.GetMessages().ToStdString() );
}

} // namespace


BOOST_AUTO_TEST_SUITE( AltiumDesignRules )


/**
 * Altium priority 1 wins, and KiCad checks the last matching rule first, so the most specific
 * rule must be written last.
 */
BOOST_AUTO_TEST_CASE( HigherPriorityIsWrittenLater )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "Clearance" ), wxT( "Clearance" ), 2, wxT( "All" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "10mil" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Ground" ), 1, wxT( "InNet('GND')" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "0.5mm" ) } } ),
    };

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules, {}, context );
    wxString                   text = converter.FormatRules( wxT( "test.PcbDoc" ) );

    int general = text.Find( wxT( "(rule \"Altium Clearance\"" ) );
    int ground = text.Find( wxT( "(rule \"Altium Clearance Ground\"" ) );

    BOOST_REQUIRE( general != wxNOT_FOUND && ground != wxNOT_FOUND );
    BOOST_CHECK_LT( general, ground );
    BOOST_CHECK( text.Contains( wxT( "(constraint clearance (min 0.254mm))" ) ) );
    BOOST_CHECK( text.Contains( wxT( "(condition \"A.NetName == 'GND'\")" ) ) );

    checkParses( text );
}


BOOST_AUTO_TEST_CASE( ScopesBecomeConditions )
{
    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter(
            {}, { altiumClass( 0, wxT( "Power" ), { wxT( "+15V" ) } ), altiumClass( 0, wxT( "All Nets" ), {}, true ) },
            context );

    auto text = [&]( const wxString& aScope ) -> wxString
    {
        ALTIUM_DESIGN_RULES::CONDITION condition = converter.TranslateScope( aScope, wxT( "A" ) );
        return std::holds_alternative<wxString>( condition )
                       ? std::get<wxString>( condition )
                       : wxString( std::get<bool>( condition ) ? "<always>" : "<never>" );
    };

    BOOST_CHECK_EQUAL( text( wxT( "All" ) ), wxT( "<always>" ) );
    BOOST_CHECK_EQUAL( text( wxT( "InNet('gnd')" ) ), wxT( "A.NetName == 'GND'" ) );
    BOOST_CHECK_EQUAL( text( wxT( "InNet('NoSuchNet')" ) ), wxT( "<never>" ) );
    BOOST_CHECK_EQUAL( text( wxT( "InNetClass('power')" ) ), wxT( "A.hasNetclass('Power')" ) );
    BOOST_CHECK_EQUAL( text( wxT( "InNetClass('All Nets')" ) ), wxT( "<always>" ) );
    BOOST_CHECK_EQUAL( text( wxT( "IsPad And InComponent('r1')" ) ),
                       wxT( "(A.Type == 'Pad' && A.Reference == 'R1')" ) );
    BOOST_CHECK_EQUAL( text( wxT( "IsVia or IsTrack" ) ), wxT( "(A.Type == 'Via' || A.Type == 'Track')" ) );
    BOOST_CHECK_EQUAL( text( wxT( "Not IsSMDPad" ) ), wxT( "!(A.Type == 'Pad' && A.Pad_Type == 'SMD')" ) );
    BOOST_CHECK_EQUAL( text( wxT( "OnLayer('Mid-Layer 1')" ) ), wxT( "A.Layer == 'In1.Cu'" ) );
    BOOST_CHECK_EQUAL( text( wxT( "HasFootprint('soic8')" ) ), wxT( "A.Library_Link == '*:SOIC8'" ) );
    BOOST_CHECK_EQUAL( text( wxT( "InNet('GND') Or InNet('NoSuchNet')" ) ), wxT( "A.NetName == 'GND'" ) );

    // Comparisons and Altium-only functions have no KiCad equivalent
    BOOST_CHECK_THROW( text( wxT( "CompPinCount < 5" ) ), std::runtime_error );
    BOOST_CHECK_THROW( text( wxT( "IsBGA" ) ), std::runtime_error );
    BOOST_CHECK_THROW( text( wxT( "IsPad Xor IsVia" ) ), std::runtime_error );
}


/**
 * The Query Helper's Altium conversion (design section 4.4): each query form the importer knows becomes the KiCad
 * condition the importer would write, for either object variable, and nothing else does.
 */
BOOST_AUTO_TEST_CASE( QueryHelperConvertsAltiumQueries )
{
    using STATUS = ALTIUM_QUERY_CONVERSION::STATUS;

    ALTIUM_RULES_BOARD_CONTEXT context = board();

    context.m_NetClassNames = { wxT( "HV" ) };
    context.m_ComponentClassNames = { wxT( "Analog" ) };

    struct CASE
    {
        const wxChar* m_query;
        const wxChar* m_variable;
        STATUS        m_status;
        const wxChar* m_expression;
    };

    const CASE cases[] = {
        { wxT( "All" ), wxT( "A" ), STATUS::ALWAYS, wxT( "" ) },
        { wxT( "InNet('gnd')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.NetName == 'GND'" ) },
        { wxT( "InNet('GND')" ), wxT( "B" ), STATUS::CONVERTED, wxT( "B.NetName == 'GND'" ) },
        { wxT( "InNetClass('HV')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.hasNetclass('HV')" ) },
        { wxT( "InNetClass('hv')" ), wxT( "B" ), STATUS::CONVERTED, wxT( "B.hasNetclass('HV')" ) },
        { wxT( "InNetClass('All Nets')" ), wxT( "A" ), STATUS::ALWAYS, wxT( "" ) },
        { wxT( "InComponent('u1')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Reference == 'U1'" ) },
        { wxT( "InComponentClass('Analog')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.hasComponentClass('Analog')" ) },
        { wxT( "IsPad" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Pad'" ) },
        { wxT( "IsSMDPad" ), wxT( "A" ), STATUS::CONVERTED, wxT( "(A.Type == 'Pad' && A.Pad_Type == 'SMD')" ) },
        { wxT( "IsThroughHolePad" ), wxT( "B" ), STATUS::CONVERTED,
          wxT( "(B.Type == 'Pad' && B.Pad_Type == 'Through-hole')" ) },
        { wxT( "IsVia" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Via'" ) },
        { wxT( "IsTrack" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Track'" ) },
        { wxT( "IsRegion" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Zone'" ) },
        { wxT( "InPolygon" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Zone'" ) },
        { wxT( "InNamedPolygon('GP')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "(A.Type == 'Zone' && A.Name == 'GP')" ) },
        { wxT( "IsText" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Text'" ) },
        { wxT( "IsComponent" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Type == 'Footprint'" ) },
        { wxT( "OnLayer('Top Layer')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Layer == 'F.Cu'" ) },
        { wxT( "OnLayer('Mid-Layer 1')" ), wxT( "B" ), STATUS::CONVERTED, wxT( "B.Layer == 'In1.Cu'" ) },
        { wxT( "OnLayer('Bottom Layer')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Layer == 'B.Cu'" ) },
        { wxT( "HasFootprint('soic8')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Library_Link == '*:SOIC8'" ) },
        { wxT( "InDifferentialPair('USB')" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.inDiffPair('USB')" ) },
        { wxT( "InNetClass('HV') And IsVia" ), wxT( "A" ), STATUS::CONVERTED,
          wxT( "(A.hasNetclass('HV') && A.Type == 'Via')" ) },
        { wxT( "IsVia or IsTrack" ), wxT( "A" ), STATUS::CONVERTED, wxT( "(A.Type == 'Via' || A.Type == 'Track')" ) },
        { wxT( "Not IsSMDPad" ), wxT( "A" ), STATUS::CONVERTED, wxT( "!(A.Type == 'Pad' && A.Pad_Type == 'SMD')" ) },
        { wxT( "InNet('GND') And (OnLayer('Top Layer') Or OnLayer('Bottom Layer'))" ), wxT( "A" ), STATUS::CONVERTED,
          wxT( "(A.NetName == 'GND' && (A.Layer == 'F.Cu' || A.Layer == 'B.Cu'))" ) },

        // Names the board lacks match nothing
        { wxT( "InNet('NoSuchNet')" ), wxT( "A" ), STATUS::NEVER, wxT( "" ) },
        { wxT( "InNetClass('Nope')" ), wxT( "A" ), STATUS::NEVER, wxT( "" ) },
        { wxT( "InNet('GND') And InComponent('Q9')" ), wxT( "A" ), STATUS::NEVER, wxT( "" ) },

        // Altium-only functions, comparisons and syntax: never a guess
        { wxT( "IsBGA" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "CompPinCount < 5" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "IsPad Xor IsVia" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "OnLayer('Keep-Out Layer')" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "InNet('GND'" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "IsVia And IsBGA" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
        { wxT( "PadIsPlated = 'False'" ), wxT( "A" ), STATUS::CONVERTED, wxT( "A.Pad_Type == 'NPTH, mechanical'" ) },
        { wxT( "PadIsPlated = 'True'" ), wxT( "A" ), STATUS::UNSUPPORTED, wxT( "" ) },
    };

    for( const CASE& item : cases )
    {
        BOOST_TEST_CONTEXT( "query: " << item.m_query << " as " << item.m_variable )
        {
            ALTIUM_QUERY_CONVERSION result =
                    ALTIUM_DESIGN_RULES::ConvertQuery( item.m_query, item.m_variable, context );

            BOOST_CHECK( result.m_Status == item.m_status );
            BOOST_CHECK_EQUAL( result.m_Expression, wxString( item.m_expression ) );

            // Anything but a clean conversion says why
            if( item.m_status != STATUS::CONVERTED )
                BOOST_CHECK( !result.m_Message.IsEmpty() );
        }
    }

    // The message names what has no equivalent, and no expression comes with it
    ALTIUM_QUERY_CONVERSION unknown =
            ALTIUM_DESIGN_RULES::ConvertQuery( wxT( "IsVia And IsBGA" ), wxT( "A" ), context );

    BOOST_CHECK( unknown.m_Message.Lower().Contains( wxT( "isbga" ) ) );
    BOOST_CHECK( unknown.m_Expression.IsEmpty() );

    ALTIUM_QUERY_CONVERSION layer =
            ALTIUM_DESIGN_RULES::ConvertQuery( wxT( "OnLayer('Keep-Out Layer')" ), wxT( "A" ), context );

    BOOST_CHECK( layer.m_Message.Contains( wxT( "Keep-Out Layer" ) ) );

    // A dropped term is reported, and the rest still converts
    ALTIUM_QUERY_CONVERSION partly =
            ALTIUM_DESIGN_RULES::ConvertQuery( wxT( "InNet('GND') Or InNet('NoSuchNet')" ), wxT( "A" ), context );

    BOOST_CHECK( partly.m_Status == STATUS::CONVERTED );
    BOOST_CHECK_EQUAL( partly.m_Expression, wxString( wxT( "A.NetName == 'GND'" ) ) );
    BOOST_CHECK( partly.m_Message.Contains( wxT( "NoSuchNet" ) ) );
}


/// The imported board saves a slash in a net's name as {slash}, which Altium's scope does not (#1237)
BOOST_AUTO_TEST_CASE( NetWithASlashIsFoundByAltiumsName )
{
    ALTIUM_RULES_BOARD_CONTEXT context;
    context.m_NetNames = { wxT( "VPP{slash}MCLR" ) };

    for( const wxString& scope : { wxString( wxT( "InNet('VPP/MCLR')" ) ), wxString( wxT( "InNet('vpp/mclr')" ) ) } )
    {
        BOOST_TEST_CONTEXT( scope )
        {
            BOOST_CHECK_EQUAL( ALTIUM_DESIGN_RULES::ConvertQuery( scope, wxT( "A" ), context ).m_Expression,
                               wxT( "A.NetName == 'VPP{slash}MCLR'" ) );
        }
    }
}


/**
 * A (First, Second) pair matches one object against each; the same scope twice means both.
 */
BOOST_AUTO_TEST_CASE( ScopePairs )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "Clearance" ), wxT( "Pair" ), 1, wxT( "InNet('GND')" ), wxT( "InNet('SIG')" ),
              { { wxT( "GAP" ), wxT( "20mil" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Star" ), 2, wxT( "InComponent('SP1')" ), wxT( "InComponent('SP1')" ),
              { { wxT( "GAP" ), wxT( "0mil" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Lone" ), 3, wxT( "All" ), wxT( "IsVia" ),
              { { wxT( "GAP" ), wxT( "12mil" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Gone" ), 4, wxT( "InNet('NoSuchNet')" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "12mil" ) } } ),
    };

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules, {}, context );
    wxString                   text = converter.FormatRules( wxT( "test.PcbDoc" ) );

    BOOST_CHECK( text.Contains( wxT( "(condition \"A.NetName == 'GND' && B.NetName == 'SIG'\")" ) ) );
    BOOST_CHECK( text.Contains( wxT( "(condition \"A.Reference == 'SP1' && B.Reference == 'SP1'\")" ) ) );
    BOOST_CHECK( text.Contains( wxT( "(condition \"A.Type == 'Via'\")" ) ) );

    BOOST_CHECK_EQUAL( statusOf( converter, wxT( "Gone" ) ), wxT( "omitted" ) );
    BOOST_CHECK( !text.Contains( wxT( "Altium Clearance Gone" ) ) );

    checkParses( text );
}


/**
 * An allowed short circuit must override every clearance rule, so it goes last; one that an
 * All/All "not allowed" rule outranks never applies in Altium and is not written.
 */
BOOST_AUTO_TEST_CASE( ShortCircuitAllowances )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "ShortCircuit" ), wxT( "StarPoint" ), 2, wxT( "InComponent('SP1')" ), wxT( "All" ),
              { { wxT( "ALLOWED" ), wxT( "TRUE" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Clearance" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "10mil" ) } } ),
        rule( wxT( "ShortCircuit" ), wxT( "ShortCircuit" ), 3, wxT( "All" ), wxT( "All" ),
              { { wxT( "ALLOWED" ), wxT( "FALSE" ) } } ),
    };

    ALTIUM_RULES_BOARD_CONTEXT context = board();

    {
        ALTIUM_DESIGN_RULES converter( rules, {}, context );
        wxString            text = converter.FormatRules( wxT( "test.PcbDoc" ) );

        BOOST_CHECK_EQUAL( statusOf( converter, wxT( "StarPoint" ) ), wxT( "ported" ) );
        BOOST_CHECK_EQUAL( statusOf( converter, wxT( "ShortCircuit" ) ), wxT( "ported-implicit" ) );
        BOOST_CHECK_GT( text.Find( wxT( "Altium ShortCircuit StarPoint" ) ), text.Find( wxT( "Altium Clearance" ) ) );
        BOOST_CHECK( text.Contains( wxT( "(constraint clearance (min -1mm))" ) ) );
        checkParses( text );
    }

    // The All/All "not allowed" rule now outranks the allowance
    rules[2] = rule( wxT( "ShortCircuit" ), wxT( "ShortCircuit" ), 1, wxT( "All" ), wxT( "All" ),
                     { { wxT( "ALLOWED" ), wxT( "FALSE" ) } } );

    ALTIUM_DESIGN_RULES converter( rules, {}, context );

    BOOST_CHECK_EQUAL( statusOf( converter, wxT( "StarPoint" ) ), wxT( "shadowed" ) );
    BOOST_CHECK( !converter.FormatRules( wxT( "test.PcbDoc" ) ).Contains( wxT( "StarPoint" ) ) );
}


BOOST_AUTO_TEST_CASE( KindsAndDisabledRules )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "Width" ), wxT( "Width" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "MINLIMIT" ), wxT( "8mil" ) },
                { wxT( "MAXLIMIT" ), wxT( "100mil" ) },
                { wxT( "PREFEREDWIDTH" ), wxT( "12mil" ) } } ),
        rule( wxT( "RoutingVias" ), wxT( "RoutingVias" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "MINWIDTH" ), wxT( "20mil" ) },
                { wxT( "WIDTH" ), wxT( "24mil" ) },
                { wxT( "MAXWIDTH" ), wxT( "50mil" ) },
                { wxT( "MINHOLEWIDTH" ), wxT( "8mil" ) },
                { wxT( "HOLEWIDTH" ), wxT( "12mil" ) },
                { wxT( "MAXHOLEWIDTH" ), wxT( "28mil" ) } } ),
        rule( wxT( "HoleSize" ), wxT( "HoleSize" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "MINLIMIT" ), wxT( "10mil" ) }, { wxT( "MAXLIMIT" ), wxT( "100mil" ) } } ),
        rule( wxT( "PlaneClearance" ), wxT( "PlaneClearance" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "CLEARANCE" ), wxT( "20mil" ) } } ),
        rule( wxT( "PolygonConnect" ), wxT( "PolygonConnect" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "CONNECTSTYLE" ), wxT( "Relief" ) },
                { wxT( "RELIEFCONDUCTORWIDTH" ), wxT( "10mil" ) },
                { wxT( "AIRGAPWIDTH" ), wxT( "10mil" ) },
                { wxT( "RELIEFENTRIES" ), wxT( "4" ) } } ),
        rule( wxT( "ComponentClearance" ), wxT( "ComponentClearance" ), 1, wxT( "All" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "10mil" ) } } ),
        rule( wxT( "FanoutControl" ), wxT( "Fanout_BGA" ), 1, wxT( "IsBGA" ), wxT( "All" ) ),
    };

    rules[5].properties[wxT( "ENABLED" )] = wxT( "FALSE" );

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules, {}, context );
    wxString                   text = converter.FormatRules( wxT( "test.PcbDoc" ) );

    BOOST_CHECK( text.Contains( wxT( "(constraint track_width (min 0.2032mm) (opt 0.3048mm) (max 2.54mm))" ) ) );
    BOOST_CHECK( text.Contains( wxT( "(constraint via_diameter (min 0.508mm) (opt 0.6096mm) (max 1.27mm))" ) ) );

    // a via hole must also satisfy the All/All hole size rule
    BOOST_CHECK( text.Contains( wxT( "(constraint hole_size (min 0.254mm) (opt 0.3048mm) (max 0.7112mm))" ) ) );

    BOOST_CHECK( text.Contains( wxT( "(layer \"In1.Cu\")" ) ) );
    BOOST_CHECK( text.Contains( wxT( "(constraint zone_connection thermal_reliefs)" ) ) );
    BOOST_CHECK( text.Contains( wxT( "# (rule \"Altium ComponentClearance\"" ) ) );

    // the disabled rule carries the marker the rules editor reads, directly above its commented block
    BOOST_CHECK( text.Contains( wxT( "#@kictium disabled\n# (rule \"Altium ComponentClearance\"" ) ) );
    BOOST_CHECK_EQUAL( static_cast<size_t>( text.Find( wxT( "#@kictium disabled" ) ) ),
                       text.rfind( wxT( "#@kictium disabled" ) ) );

    BOOST_CHECK_EQUAL( statusOf( converter, wxT( "ComponentClearance" ) ), wxT( "ported-disabled" ) );
    BOOST_CHECK_EQUAL( statusOf( converter, wxT( "Fanout_BGA" ) ), wxT( "omitted" ) );

    checkParses( text );
}


/// Altium writes an annular ring rule's value as MINIMUMRING
BOOST_AUTO_TEST_CASE( AnnularRingOfAltiumsKey )
{
    std::vector<ARULE6> rules = { rule( wxT( "MinimumAnnularRing" ), wxT( "Ring" ), 1, wxT( "All" ), wxT( "All" ),
                                        { { wxT( "MINIMUMRING" ), wxT( "0.15mm" ) } } ) };

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules, {}, context );

    BOOST_CHECK( statusOf( converter, wxT( "Ring" ) ) == wxT( "ported" ) );
    BOOST_CHECK( converter.FormatRules( wxT( "test" ) ).Contains( wxT( "annular_width (min 0.15mm)" ) ) );
}


/**
 * KiCad's board minimums are a floor under every rule, so they must come down to the smallest
 * value an enabled rule asks for.
 */
BOOST_AUTO_TEST_CASE( BoardMinimumsComeDown )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "Clearance" ), wxT( "Clearance" ), 2, wxT( "All" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "10mil" ) } } ),
        rule( wxT( "Clearance" ), wxT( "Star" ), 1, wxT( "InComponent('SP1')" ), wxT( "InComponent('SP1')" ),
              { { wxT( "GAP" ), wxT( "0mil" ) } } ),
    };

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules, {}, context );
    BOARD_DESIGN_SETTINGS      settings( nullptr, "test" );

    settings.m_MinClearance = pcbIUScale.mmToIU( 0.254 );
    converter.ApplyBoardMinimums( settings );

    BOOST_CHECK_EQUAL( settings.m_MinClearance, 0 );
}


BOOST_AUTO_TEST_CASE( ComponentClassesAreAssigned )
{
    std::vector<ARULE6> rules = {
        rule( wxT( "Clearance" ), wxT( "HighVoltage" ), 1, wxT( "InComponentClass('HV')" ), wxT( "All" ),
              { { wxT( "GAP" ), wxT( "2mm" ) } } ),
    };

    ALTIUM_RULES_BOARD_CONTEXT context = board();
    ALTIUM_DESIGN_RULES        converter( rules,
                                          { altiumClass( 1, wxT( "HV" ), { wxT( "U1" ), wxT( "R9" ) } ),
                                            altiumClass( 1, wxT( "Unused" ), { wxT( "R1" ) } ) },
                                          context );
    wxString                   text = converter.FormatRules( wxT( "test.PcbDoc" ) );

    BOOST_CHECK( text.Contains( wxT( "(condition \"A.hasComponentClass('HV')\")" ) ) );

    // KiCad assigns classes in the board setup, not in the rules file; only the classes a rule
    // tests for, and only the designators the board has
    BOOST_CHECK( !text.Contains( wxT( "assign_component_class" ) ) );

    auto classes = converter.GetComponentClasses();

    BOOST_REQUIRE_EQUAL( classes.size(), 1 );
    BOOST_CHECK_EQUAL( classes[0].first, wxT( "HV" ) );
    BOOST_CHECK( classes[0].second == std::vector<wxString>( { wxT( "U1" ) } ) );

    checkParses( text );
}


/**
 * The importer hands the translated rules over for the new board, in a file KiCad can read.
 */
BOOST_AUTO_TEST_CASE( ImporterProvidesRules )
{
    for( const char* path :
         { "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc", "plugins/altium/HiFive/HiFive1.B01.PcbDoc",
           "plugins/altium/eDP_adapter_dvt1_source/eDP_adapter_dvt1.PcbDoc" } )
    {
        BOOST_TEST_CONTEXT( path )
        {
            PCB_IO_ALTIUM_DESIGNER plugin;
            std::unique_ptr<BOARD> loaded = plugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + path, nullptr );

            BOOST_REQUIRE( loaded );

            wxString text = plugin.GetImportedDesignRules();

            BOOST_CHECK( text.StartsWith( wxT( "(version 1)\n" ) ) );
            BOOST_CHECK( text.Contains( wxT( "(constraint clearance (min " ) ) );
            checkParses( text );
        }
    }

    // Fastino keeps a Width rule for its 50R netclass
    PCB_IO_ALTIUM_DESIGNER plugin;
    plugin.LoadBoard( KI_TEST::GetPcbnewTestDataDir() + "plugins/altium/issue24456/Fastino_Ground_Isolator.PcbDoc",
                      nullptr );

    BOOST_CHECK( plugin.GetImportedDesignRules().Contains( wxT( "A.hasNetclass('50R')" ) ) );
}


BOOST_AUTO_TEST_SUITE_END()

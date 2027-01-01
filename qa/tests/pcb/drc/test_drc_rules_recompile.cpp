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

#include <qa_utils/wx_utils/latin1_locale.h>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_engine.h>
#include <drc/drc_rule.h>
#include <drc/drc_rule_condition.h>
#include <netclass.h>
#include <netinfo.h>
#include <pcb_track.h>
#include <project/net_settings.h>

#include <clocale>
#include <memory>
#include <optional>

#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/string.h>

// Every answer the DRC engine keeps from one compile of the rules to the next must be the new rules' answer (#812).
// DRC_ENGINE::resetRules() is the one place that drops them, and both InitEngine() overloads start there (#560); each
// case compiles a rule set A, then B, and asks again. The own clearance has its cases in DRCOwnClearanceCache.
//
// The two rule-analysis flags the router reads are recomputed at the end of every compileRules(), not dropped in
// resetRules(), on purpose: a compile that throws keeps the earlier set's flags, and a stale "true" only makes the
// router key its clearances by more than it needs to.

namespace
{
int mm( double aMillimeters )
{
    return pcbIUScale.mmToIU( aMillimeters );
}


struct RECOMPILE_FIXTURE
{
    RECOMPILE_FIXTURE()
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        settings.m_MinClearance = mm( 0.1 );

        // Two tracks on nets of their own, far apart, so only the rules decide the clearance between them
        for( int ii = 0; ii < 2; ++ii )
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, wxString::Format( wxS( "N%d" ), ii + 1 ), ii + 1 );
            m_board.Add( net );

            m_tracks[ii] = new PCB_TRACK( &m_board );
            m_tracks[ii]->SetLayer( F_Cu );
            m_tracks[ii]->SetStart( VECTOR2I( 0, mm( 10 * ii ) ) );
            m_tracks[ii]->SetEnd( VECTOR2I( mm( 5 ), mm( 10 * ii ) ) );
            m_tracks[ii]->SetWidth( mm( 0.2 ) );
            m_tracks[ii]->SetNet( net );
            m_board.Add( m_tracks[ii] );
        }

        m_engine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        settings.m_DRCEngine = m_engine;
    }

    ~RECOMPILE_FIXTURE() { m_board.GetDesignSettings().m_DRCEngine.reset(); }

    /// The board's own rules only (the netclasses and the board minimums), with the default netclass's clearance
    void compileBoardRules( int aNetclassClearance )
    {
        m_board.GetDesignSettings().m_NetSettings->GetDefaultNetclass()->SetClearance( aNetclassClearance );
        m_engine->InitEngine( wxFileName() );
    }

    /// One rule, with \a aType's minimum \a aMinimum, under \a aCondition when it is not empty
    void compileOneRule( DRC_CONSTRAINT_T aType, int aMinimum, const wxString& aCondition = wxEmptyString )
    {
        std::shared_ptr<DRC_RULE> rule = std::make_shared<DRC_RULE>( wxS( "recompile" ) );
        DRC_CONSTRAINT            constraint( aType );
        constraint.Value().SetMin( aMinimum );
        rule->AddConstraint( constraint );

        if( !aCondition.IsEmpty() )
            rule->m_Condition = new DRC_RULE_CONDITION( aCondition );

        m_engine->InitEngine( rule );
    }

    int clearanceBetweenTracks()
    {
        DRC_CONSTRAINT constraint = m_engine->EvalRules( CLEARANCE_CONSTRAINT, m_tracks[0], m_tracks[1], F_Cu );
        return constraint.Value().HasMin() ? constraint.Value().Min() : 0;
    }

    BOARD                       m_board;
    PCB_TRACK*                  m_tracks[2] = { nullptr, nullptr };
    std::shared_ptr<DRC_ENGINE> m_engine;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( DRCRulesRecompile, RECOMPILE_FIXTURE )


// A rules file is UTF-8 whatever the locale of the program reading it (#1192): read by the locale, its lines with other
// than ASCII letters were lost in the "C" locale, and garbled by a Windows code page
BOOST_AUTO_TEST_CASE( ARulesFileIsReadAsUtf8InAnyLocale )
{
    m_tracks[0]->GetNet()->SetNetname( wxString::FromUTF8( "Gr\xC3\xB6\xC3\x9F"
                                                           "e" ) );

    const wxString    ruleName = wxString::FromUTF8( "\xC3\x9C"
                                                     "ber \xE5\xB9\x85" );
    const std::string rules = "(version 1)\n"
                              "# Bohrungen \xC3\xBC"
                              "ber alles\n"
                              "(rule \"\xC3\x9C"
                              "ber \xE5\xB9\x85\"\n"
                              "  (condition \"A.NetName == 'Gr\xC3\xB6\xC3\x9F"
                              "e'\")\n"
                              "  (constraint clearance (min 0.7mm)))\n";

    wxFileName file( wxFileName::CreateTempFileName( wxS( "kictium-rules" ) ) );
    {
        wxFFile out( file.GetFullPath(), wxS( "wb" ) );
        BOOST_REQUIRE( out.Write( rules.data(), rules.size() ) == rules.size() );
    }

    const std::string locale = std::setlocale( LC_CTYPE, nullptr );

    for( const char* name : { "C", "C.UTF-8" } )
    {
        BOOST_TEST_CONTEXT( name )
        {
            std::setlocale( LC_CTYPE, name );

            compileBoardRules( mm( 0.15 ) );
            BOOST_CHECK_NO_THROW( m_engine->InitEngine( file ) );

            DRC_CONSTRAINT constraint = m_engine->EvalRules( CLEARANCE_CONSTRAINT, m_tracks[0], m_tracks[1], F_Cu );

            BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.7 ) );
            BOOST_CHECK( constraint.GetParentRule() && constraint.GetParentRule()->m_Name == ruleName );
        }
    }

    // The condition compiled must not go by the locale's conversion either (a Windows code page, macOS in "C")
    {
        const KI_TEST::SCOPED_LATIN1_LOCALE latin1;

        compileBoardRules( mm( 0.15 ) );
        BOOST_CHECK_NO_THROW( m_engine->InitEngine( file ) );
        BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.7 ) );
    }

    std::setlocale( LC_CTYPE, locale.c_str() );
    wxRemoveFile( file.GetFullPath() );
}


// The netclass clearances point into the implicit rules a compile makes; the next compile's netclass answers
BOOST_AUTO_TEST_CASE( TheNetclassClearanceIsTheNewRules )
{
    compileBoardRules( mm( 0.2 ) );
    BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.2 ) );

    compileBoardRules( mm( 0.4 ) );
    BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.4 ) );

    compileBoardRules( mm( 0.3 ) );
    BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.3 ) );
}


// A netclass whose clearance is taken away between compiles has no clearance rule in the new set, and the board's
// minimum answers; the old rule, which the compile destroyed, must not
BOOST_AUTO_TEST_CASE( ANetclassClearanceTakenAwayIsNotServedFromTheOldRules )
{
    compileBoardRules( mm( 0.4 ) );
    BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.4 ) );

    m_board.GetDesignSettings().m_NetSettings->GetDefaultNetclass()->SetClearance( std::optional<int>() );
    m_engine->InitEngine( wxFileName() );
    BOOST_CHECK_EQUAL( clearanceBetweenTracks(), mm( 0.1 ) );
}


// The router keys its clearance caches by these two flags, so they must describe the rules compiled now
BOOST_AUTO_TEST_CASE( TheRuleAnalysisFlagsAreTheNewRules )
{
    compileOneRule( CLEARANCE_CONSTRAINT, mm( 0.5 ), wxS( "A.intersectsCourtyard('U1')" ) );
    BOOST_CHECK( m_engine->HasGeometryDependentRules() );
    BOOST_CHECK( m_engine->DoClearanceRulesReadGeometry() );

    compileOneRule( CLEARANCE_CONSTRAINT, mm( 0.5 ) );
    BOOST_CHECK( !m_engine->HasGeometryDependentRules() );
    BOOST_CHECK( !m_engine->DoClearanceRulesReadGeometry() );

    compileOneRule( CLEARANCE_CONSTRAINT, mm( 0.5 ), wxS( "A.intersectsCourtyard('U1')" ) );
    BOOST_CHECK( m_engine->HasGeometryDependentRules() );
    BOOST_CHECK( m_engine->DoClearanceRulesReadGeometry() );
}


// Which constraint types have rules, and their worst values, are the new rules' alone
BOOST_AUTO_TEST_CASE( TheConstraintTypesAndWorstValuesAreTheNewRules )
{
    DRC_CONSTRAINT worst;

    compileOneRule( HOLE_CLEARANCE_CONSTRAINT, mm( 0.5 ) );
    BOOST_CHECK( m_engine->HasRulesForConstraintType( HOLE_CLEARANCE_CONSTRAINT ) );
    BOOST_CHECK( !m_engine->HasRulesForConstraintType( EDGE_CLEARANCE_CONSTRAINT ) );
    BOOST_REQUIRE( m_engine->QueryWorstConstraint( HOLE_CLEARANCE_CONSTRAINT, worst ) );
    BOOST_CHECK_EQUAL( worst.GetValue().Min(), mm( 0.5 ) );

    compileOneRule( EDGE_CLEARANCE_CONSTRAINT, mm( 0.3 ) );
    BOOST_CHECK( !m_engine->HasRulesForConstraintType( HOLE_CLEARANCE_CONSTRAINT ) );
    BOOST_CHECK( m_engine->HasRulesForConstraintType( EDGE_CLEARANCE_CONSTRAINT ) );
    BOOST_CHECK( !m_engine->QueryWorstConstraint( HOLE_CLEARANCE_CONSTRAINT, worst ) );
    BOOST_REQUIRE( m_engine->QueryWorstConstraint( EDGE_CLEARANCE_CONSTRAINT, worst ) );
    BOOST_CHECK_EQUAL( worst.GetValue().Min(), mm( 0.3 ) );

    // A smaller value under the same type: the worst is the new one, not the larger one before
    compileOneRule( EDGE_CLEARANCE_CONSTRAINT, mm( 0.2 ) );
    BOOST_REQUIRE( m_engine->QueryWorstConstraint( EDGE_CLEARANCE_CONSTRAINT, worst ) );
    BOOST_CHECK_EQUAL( worst.GetValue().Min(), mm( 0.2 ) );
}


BOOST_AUTO_TEST_SUITE_END()

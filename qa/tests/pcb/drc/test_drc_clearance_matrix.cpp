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
#include <drc/drc_engine.h>
#include <drc/rule_editor/drc_re_loaded_rule.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rule_view.h>
#include <footprint.h>
#include <netclass.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_track.h>
#include <project/net_settings.h>

#include <wx/ffile.h>
#include <wx/filename.h>


namespace
{

int mm( double aValue )
{
    return pcbIUScale.mmToIU( aValue );
}

using OBJECT = DRC_MATRIX_OBJECT;

const wxString BASE_RULE = wxS( "(version 1)\n"
                                "(rule \"Clearance_Base\"\n"
                                "\t(constraint clearance (min 0.3mm)))\n" );


/// A board with a track, a second track, a via, an SMD pad and a through-hole pad, each on a net of its own, far enough
/// apart that nothing but the rules decides what is asked of each pair
struct MATRIX_FIXTURE
{
    MATRIX_FIXTURE() :
            m_document( &m_board )
    {
        m_board.SetCopperLayerCount( 2 );

        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        if( !settings.m_NetSettings )
            settings.m_NetSettings = std::make_shared<NET_SETTINGS>( nullptr, "" );

        settings.m_NetSettings->GetDefaultNetclass()->SetClearance( mm( 0.2 ) );
        settings.m_MinClearance = mm( 0.1 );

        int netNumber = 1;

        auto addNet = [&]()
        {
            NETINFO_ITEM* net = new NETINFO_ITEM( &m_board, wxString::Format( wxS( "N%d" ), netNumber ), netNumber );

            ++netNumber;
            m_board.Add( net );
            return net;
        };

        m_track = new PCB_TRACK( &m_board );
        m_track->SetLayer( F_Cu );
        m_track->SetStart( VECTOR2I( 0, 0 ) );
        m_track->SetEnd( VECTOR2I( mm( 5 ), 0 ) );
        m_track->SetWidth( mm( 0.2 ) );
        m_track->SetNet( addNet() );
        m_board.Add( m_track );

        m_otherTrack = new PCB_TRACK( &m_board );
        m_otherTrack->SetLayer( F_Cu );
        m_otherTrack->SetStart( VECTOR2I( 0, mm( 10 ) ) );
        m_otherTrack->SetEnd( VECTOR2I( mm( 5 ), mm( 10 ) ) );
        m_otherTrack->SetWidth( mm( 0.2 ) );
        m_otherTrack->SetNet( addNet() );
        m_board.Add( m_otherTrack );

        m_via = new PCB_VIA( &m_board );
        m_via->SetPosition( VECTOR2I( mm( 20 ), 0 ) );
        m_via->SetWidth( PADSTACK::ALL_LAYERS, mm( 0.6 ) );
        m_via->SetDrill( mm( 0.3 ) );
        m_via->SetNet( addNet() );
        m_board.Add( m_via );

        FOOTPRINT* footprint = new FOOTPRINT( &m_board );

        m_board.Add( footprint );

        m_smdPad = new PAD( footprint );
        m_smdPad->SetAttribute( PAD_ATTRIB::SMD );
        m_smdPad->SetLayerSet( PAD::SMDMask() );
        m_smdPad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 1 ), mm( 1 ) ) );
        m_smdPad->SetPosition( VECTOR2I( mm( 30 ), 0 ) );
        m_smdPad->SetNet( addNet() );
        footprint->Add( m_smdPad );

        m_thPad = new PAD( footprint );
        m_thPad->SetAttribute( PAD_ATTRIB::PTH );
        m_thPad->SetLayerSet( PAD::PTHMask() );
        m_thPad->SetSize( PADSTACK::ALL_LAYERS, VECTOR2I( mm( 1.5 ), mm( 1.5 ) ) );
        m_thPad->SetDrillSize( VECTOR2I( mm( 0.8 ), mm( 0.8 ) ) );
        m_thPad->SetPosition( VECTOR2I( mm( 40 ), 0 ) );
        m_thPad->SetNet( addNet() );
        footprint->Add( m_thPad );

        m_document.SetText( BASE_RULE );
    }

    /// Save the document's rules and have the engine read them
    void startEngine( const wxString& aText )
    {
        m_rulesFile = wxFileName( wxFileName::GetTempDir(), wxS( "clearance_matrix_rules.kicad_dru" ) );

        {
            wxFFile file( m_rulesFile.GetFullPath(), wxS( "w" ) );

            file.Write( aText );
        }

        BOARD_DESIGN_SETTINGS& settings = m_board.GetDesignSettings();

        settings.m_DRCEngine = std::make_shared<DRC_ENGINE>( &m_board, &settings );
        settings.m_DRCEngine->InitEngine( m_rulesFile );
    }

    ~MATRIX_FIXTURE()
    {
        if( m_rulesFile.IsOk() && m_rulesFile.FileExists() )
            wxRemoveFile( m_rulesFile.GetFullPath() );
    }

    int clearance( BOARD_ITEM* aFirst, BOARD_ITEM* aSecond )
    {
        return m_board.GetDesignSettings()
                .m_DRCEngine->EvalRules( CLEARANCE_CONSTRAINT, aFirst, aSecond, F_Cu )
                .GetValue()
                .Min();
    }

    /// The matrix of the rule at the top of the document with the cells set, written
    void write( const DRC_CLEARANCE_MATRIX& aMatrix )
    {
        std::vector<int> old = DRC_CLEARANCE_MATRIX::FindRules( m_document, 0 );

        DRC_CLEARANCE_MATRIX::Write( m_document, 0, old, &aMatrix, mm( 0.3 ) );
    }

    BOARD             m_board;
    DRC_RULE_DOCUMENT m_document;
    wxFileName        m_rulesFile;

    PCB_TRACK* m_track;
    PCB_TRACK* m_otherTrack;
    PCB_VIA*   m_via;
    PAD*       m_smdPad;
    PAD*       m_thPad;
};

} // namespace


BOOST_AUTO_TEST_SUITE( DRC_CLEARANCE_MATRIX_TESTS )


BOOST_AUTO_TEST_CASE( TheKindsAreAltiumsInAltiumsOrder )
{
    const std::vector<wxString> names = { wxS( "Track" ), wxS( "SMD Pad" ), wxS( "TH Pad" ),
                                          wxS( "Via" ),   wxS( "Copper" ),  wxS( "Text" ) };

    BOOST_REQUIRE_EQUAL( DRC_CLEARANCE_MATRIX::OBJECT_COUNT, (int) names.size() );

    for( int i = 0; i < DRC_CLEARANCE_MATRIX::OBJECT_COUNT; ++i )
        BOOST_CHECK_EQUAL( DRC_CLEARANCE_MATRIX::ObjectName( static_cast<OBJECT>( i ) ), names[i] );
}


BOOST_AUTO_TEST_CASE( ACellIsAPairEitherWayRound )
{
    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::VIA, OBJECT::TRACK, mm( 0.5 ) );

    BOOST_CHECK_EQUAL( matrix.Get( OBJECT::TRACK, OBJECT::VIA ), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( matrix.Get( OBJECT::VIA, OBJECT::TRACK ), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( matrix.Get( OBJECT::TRACK, OBJECT::TRACK ), mm( 0.3 ) );
}


BOOST_FIXTURE_TEST_CASE( ACellEditMakesARuleWhoseConditionTargetsThePair, MATRIX_FIXTURE )
{
    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 1u );
    BOOST_REQUIRE( m_document.Entries()[0].panelType == MINIMUM_CLEARANCE );

    // No cell rule yet: nothing to read
    BOOST_CHECK( !DRC_CLEARANCE_MATRIX::Read( m_document, 0, mm( 0.3 ) ) );

    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    write( matrix );

    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 2u );

    const DRC_RE_LOADED_PANEL_ENTRY& cell = m_document.Entries()[1];

    BOOST_CHECK( cell.panelType == MINIMUM_CLEARANCE );
    BOOST_CHECK_EQUAL( cell.ruleName, wxS( "Clearance_Base (matrix 1)" ) );
    BOOST_CHECK_EQUAL( cell.condition, wxS( "((A.Type == 'Track' && B.Type == 'Via'))" ) );

    wxString text = m_document.GetText();

    BOOST_CHECK_MESSAGE( text.Contains( wxS( "(min 0.5mm)" ) ), text );
    BOOST_CHECK_MESSAGE( text.Contains( wxS( "A.Type == 'Track' && B.Type == 'Via'" ) ), text );

    // The rule itself is as it was
    BOOST_CHECK_EQUAL( m_document.Entries()[0].ruleName, wxS( "Clearance_Base" ) );
}


BOOST_FIXTURE_TEST_CASE( TheEngineAppliesTheCellOnlyToItsPair, MATRIX_FIXTURE )
{
    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    matrix.Set( OBJECT::SMD_PAD, OBJECT::VIA, mm( 0.45 ) );
    write( matrix );

    startEngine( m_document.GetText() );

    // The pair, whichever way round the engine meets it
    BOOST_CHECK_EQUAL( clearance( m_track, m_via ), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( clearance( m_via, m_track ), mm( 0.5 ) );

    // The pad kinds are told apart: an SMD pad has a cell, a through-hole pad does not
    BOOST_CHECK_EQUAL( clearance( m_smdPad, m_via ), mm( 0.45 ) );
    BOOST_CHECK_EQUAL( clearance( m_thPad, m_via ), mm( 0.3 ) );

    // Every other pair has the rule's value
    BOOST_CHECK_EQUAL( clearance( m_track, m_otherTrack ), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( clearance( m_track, m_smdPad ), mm( 0.3 ) );
    BOOST_CHECK_EQUAL( clearance( m_track, m_thPad ), mm( 0.3 ) );
}


BOOST_FIXTURE_TEST_CASE( AMatrixReadsBackAsTheCellsThatWereWritten, MATRIX_FIXTURE )
{
    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    matrix.Set( OBJECT::SMD_PAD, OBJECT::SMD_PAD, mm( 0.25 ) );
    matrix.Set( OBJECT::TEXT, OBJECT::COPPER, mm( 0.7 ) );
    write( matrix );

    // The document, saved and read again as the editor will read it
    DRC_RULE_DOCUMENT reopened( &m_board );

    reopened.SetText( m_document.GetText() );

    std::optional<DRC_CLEARANCE_MATRIX> cells = DRC_CLEARANCE_MATRIX::Read( reopened, 0, mm( 0.3 ) );

    BOOST_REQUIRE( cells );

    const DRC_CLEARANCE_MATRIX& readBack = *cells;

    BOOST_CHECK( readBack == matrix );
    BOOST_CHECK_EQUAL( readBack.Get( OBJECT::VIA, OBJECT::TRACK ), mm( 0.5 ) );
    BOOST_CHECK_EQUAL( readBack.Get( OBJECT::SMD_PAD, OBJECT::SMD_PAD ), mm( 0.25 ) );
    BOOST_CHECK_EQUAL( readBack.Get( OBJECT::COPPER, OBJECT::TEXT ), mm( 0.7 ) );
    BOOST_CHECK_EQUAL( readBack.Get( OBJECT::TH_PAD, OBJECT::TH_PAD ), mm( 0.3 ) );

    // A rule with no cells reads as Simple
    DRC_RULE_DOCUMENT plain( &m_board );

    plain.SetText( BASE_RULE );
    BOOST_CHECK( !DRC_CLEARANCE_MATRIX::Read( plain, 0, mm( 0.3 ) ) );
}


BOOST_FIXTURE_TEST_CASE( EqualCellsCollapseIntoOneRuleAndUnequalOnesSplit, MATRIX_FIXTURE )
{
    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    // Two cells of 0.5 mm, one of 0.4 mm
    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    matrix.Set( OBJECT::SMD_PAD, OBJECT::VIA, mm( 0.5 ) );
    matrix.Set( OBJECT::TEXT, OBJECT::TEXT, mm( 0.4 ) );
    write( matrix );

    // The rule and one rule for each value: smallest first
    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 3u );
    BOOST_CHECK_EQUAL( m_document.Entries()[1].ruleName, wxS( "Clearance_Base (matrix 1)" ) );
    BOOST_CHECK_EQUAL( m_document.Entries()[2].ruleName, wxS( "Clearance_Base (matrix 2)" ) );

    std::optional<std::vector<DRC_CLEARANCE_MATRIX::PAIR>> single =
            DRC_CLEARANCE_MATRIX::ParseGroupCondition( m_document.Entries()[1].condition );
    std::optional<std::vector<DRC_CLEARANCE_MATRIX::PAIR>> pair =
            DRC_CLEARANCE_MATRIX::ParseGroupCondition( m_document.Entries()[2].condition );

    BOOST_REQUIRE( single && pair );
    BOOST_CHECK_EQUAL( single->size(), 1u );
    BOOST_CHECK_EQUAL( pair->size(), 2u );
    BOOST_CHECK( m_document.Entries()[2].condition.Contains( wxS( " || " ) ) );

    // Making the cells equal again leaves no cell rule: Simple
    DRC_CLEARANCE_MATRIX equal( mm( 0.3 ) );

    write( equal );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 1u );

    // Changing one cell of a group splits it
    matrix.Set( OBJECT::SMD_PAD, OBJECT::VIA, mm( 0.6 ) );
    write( matrix );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 4u );
}


BOOST_FIXTURE_TEST_CASE( ACellRuleKeepsTheRulesScopeAndLayer, MATRIX_FIXTURE )
{
    m_document.SetText( wxS( "(version 1)\n"
                             "(rule \"Clearance_Base\"\n"
                             "\t(layer \"F.Cu\")\n"
                             "\t(constraint clearance (min 0.3mm))\n"
                             "\t(condition \"A.NetName == 'N1' || A.NetName == 'N2'\"))\n" ) );

    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 1u );

    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    write( matrix );

    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 2u );

    const DRC_RE_LOADED_PANEL_ENTRY& cell = m_document.Entries()[1];

    // An `||` in the scope is bracketed so the cell cannot be taken with one of its alternatives
    BOOST_CHECK_EQUAL( cell.condition, wxS( "(A.NetName == 'N1' || A.NetName == 'N2') && "
                                            "((A.Type == 'Track' && B.Type == 'Via'))" ) );
    BOOST_CHECK_EQUAL( cell.layerSource, m_document.Entries()[0].layerSource );
    BOOST_CHECK( cell.layerCondition == m_document.Entries()[0].layerCondition );

    // And it reads back, through a save
    DRC_RULE_DOCUMENT reopened( &m_board );

    reopened.SetText( m_document.GetText() );

    std::optional<DRC_CLEARANCE_MATRIX> readBack = DRC_CLEARANCE_MATRIX::Read( reopened, 0, mm( 0.3 ) );

    BOOST_REQUIRE( readBack );
    BOOST_CHECK( *readBack == matrix );
}


BOOST_FIXTURE_TEST_CASE( TheCellsFollowTheirRuleThroughARename, MATRIX_FIXTURE )
{
    DRC_CLEARANCE_MATRIX matrix( mm( 0.3 ) );

    matrix.Set( OBJECT::TRACK, OBJECT::VIA, mm( 0.5 ) );
    write( matrix );

    std::vector<int> before = DRC_CLEARANCE_MATRIX::FindRules( m_document, 0 );

    BOOST_REQUIRE_EQUAL( before.size(), 1u );

    // The rule is renamed, as the page does, and its cells written again
    DRC_RE_LOADED_PANEL_ENTRY renamed = m_document.Entries()[0];

    renamed.ruleName = wxS( "Clearance_Renamed" );
    renamed.constraintData->SetRuleName( renamed.ruleName );
    renamed.constraintData->SetGeneratedRule( wxEmptyString );
    m_document.UpdateEntry( 0, renamed );

    // Under the new name nothing is a cell of it yet
    BOOST_CHECK( DRC_CLEARANCE_MATRIX::FindRules( m_document, 0 ).empty() );

    DRC_CLEARANCE_MATRIX::Write( m_document, 0, before, &matrix, mm( 0.3 ) );

    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 2u );
    BOOST_CHECK_EQUAL( m_document.Entries()[1].ruleName, wxS( "Clearance_Renamed (matrix 1)" ) );
    BOOST_CHECK( DRC_CLEARANCE_MATRIX::Read( m_document, 0, mm( 0.3 ) ) == matrix );

    // Copying the rule copies its cells
    int copy = m_document.Duplicate( 0 );

    BOOST_REQUIRE_GE( copy, 0 );
    DRC_CLEARANCE_MATRIX::CopyCellRules( m_document, 0, copy );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 4u );
    BOOST_CHECK( DRC_CLEARANCE_MATRIX::Read( m_document, copy, mm( 0.3 ) ) == matrix );
}


BOOST_FIXTURE_TEST_CASE( ARuleOfTheUsersOwnIsNotACellRule, MATRIX_FIXTURE )
{
    m_document.SetText( wxS( "(version 1)\n"
                             "(rule \"Clearance_Base\"\n"
                             "\t(constraint clearance (min 0.3mm)))\n"
                             "(rule \"Clearance_Base (matrix 1)\"\n"
                             "\t(constraint clearance (min 0.9mm))\n"
                             "\t(condition \"A.Type == 'Track'\"))\n" ) );

    // Named like a cell, but its condition is not a group of pairs
    BOOST_CHECK( !DRC_CLEARANCE_MATRIX::Read( m_document, 0, mm( 0.3 ) ) );
    BOOST_CHECK( DRC_CLEARANCE_MATRIX::IsCellRuleName( wxS( "Clearance_Base (matrix 1)" ) ) );
    BOOST_CHECK( !DRC_CLEARANCE_MATRIX::IsCellRuleName( wxS( "Clearance_Base" ) ) );
    BOOST_CHECK( !DRC_CLEARANCE_MATRIX::IsCellRuleName( wxS( "Clearance (matrix)" ) ) );
}


BOOST_FIXTURE_TEST_CASE( WritingTheMatrixKeepsACellRuleEditedByHandAndItsName, MATRIX_FIXTURE )
{
    // The first was a cell rule until its user added a net to it; the second is one still
    m_document.SetText( wxS( "(version 1)\n"
                             "(rule \"Clearance_Base\"\n"
                             "\t(constraint clearance (min 0.3mm)))\n"
                             "(rule \"Clearance_Base (matrix 1)\"\n"
                             "\t(constraint clearance (min 0.9mm))\n"
                             "\t(condition \"((A.Type == 'Track' && B.Type == 'Via')) && A.NetName == 'N1'\"))\n"
                             "(rule \"Clearance_Base (matrix 2)\"\n"
                             "\t(constraint clearance (min 0.5mm))\n"
                             "\t(condition \"((A.Type == 'Text' && B.Type == 'Text'))\"))\n" ) );

    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 3u );

    const wxString handCondition = m_document.Entries()[1].condition;

    auto handRules = [&]()
    {
        int count = 0;

        for( const DRC_RE_LOADED_PANEL_ENTRY& entry : m_document.Entries() )
        {
            if( entry.ruleName == wxS( "Clearance_Base (matrix 1)" ) )
            {
                BOOST_CHECK_EQUAL( entry.condition, handCondition );
                ++count;
            }
        }

        return count;
    };

    std::optional<DRC_CLEARANCE_MATRIX> cells = DRC_CLEARANCE_MATRIX::Read( m_document, 0, mm( 0.3 ) );

    BOOST_REQUIRE( cells );
    cells->Set( OBJECT::SMD_PAD, OBJECT::SMD_PAD, mm( 0.25 ) );
    write( *cells );

    // The user's rule is the only one of its name, and the two cell values have names of their own
    BOOST_CHECK_EQUAL( handRules(), 1 );
    BOOST_REQUIRE_EQUAL( m_document.Entries().size(), 4u );
    BOOST_CHECK_EQUAL( m_document.Entries()[1].ruleName, wxS( "Clearance_Base (matrix 2)" ) );
    BOOST_CHECK_EQUAL( m_document.Entries()[2].ruleName, wxS( "Clearance_Base (matrix 3)" ) );

    wxString text = m_document.GetText();

    BOOST_CHECK_MESSAGE( text.Contains( wxS( "(min 0.9mm)" ) ) && text.Contains( wxS( "A.NetName == 'N1'" ) ), text );

    // Simple removes the cell rules and nothing else
    DRC_CLEARANCE_MATRIX::Write( m_document, 0, DRC_CLEARANCE_MATRIX::FindRules( m_document, 0 ), nullptr, mm( 0.3 ) );

    BOOST_CHECK_EQUAL( handRules(), 1 );
    BOOST_CHECK_EQUAL( m_document.Entries().size(), 2u );
}


BOOST_AUTO_TEST_SUITE_END()

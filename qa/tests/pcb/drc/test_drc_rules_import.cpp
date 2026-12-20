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
#include <pcb_utils/board_file_utils.h>
#include <pcb_utils/board_test_utils.h>

#include <memory>

#include <board.h>
#include <board_design_settings.h>
#include <drc/drc_item.h>
#include <drc/rule_editor/drc_rule_document.h>
#include <drc/rule_editor/drc_rules_import.h>
#include <settings/settings_manager.h>
#include <widgets/report_severity.h>

// The Design Rules dialog's import of another board's settings, in the model (#852): each option takes its own
// settings from the other board and leaves everything else as it was.

namespace
{
/// This board, and another loaded with its project and rules file, whose settings differ from this one's
struct IMPORT_FIXTURE
{
    IMPORT_FIXTURE() :
            m_document( &m_board )
    {
        KI_TEST::LoadBoard( m_settingsManager, "via_off_center", m_other );
        BOOST_REQUIRE( m_other );

        // The loader leaves the file name empty; the editor sets it when it opens a board, and the rules file is
        // found beside it
        m_other->SetFileName( wxString::FromUTF8( KI_TEST::GetPcbnewTestDataDir() + "via_off_center.kicad_pcb" ) );

        BOARD_DESIGN_SETTINGS& other = m_other->GetDesignSettings();
        other.m_MinClearance = pcbIUScale.mmToIU( 0.37 );
        other.m_HoleToHoleMin = pcbIUScale.mmToIU( 0.41 );
        other.m_SolderMaskExpansion = pcbIUScale.mmToIU( 0.07 );
        other.m_SolderPasteMargin = -pcbIUScale.mmToIU( 0.03 );
        other.m_DRCSeverities[DRCE_CLEARANCE] = RPT_SEVERITY_WARNING;

        BOARD_DESIGN_SETTINGS& mine = m_board.GetDesignSettings();
        mine.m_MinClearance = pcbIUScale.mmToIU( 0.11 );
        mine.m_HoleToHoleMin = pcbIUScale.mmToIU( 0.12 );
        mine.m_SolderMaskExpansion = pcbIUScale.mmToIU( 0.01 );
        mine.m_SolderPasteMargin = 0;
        mine.m_DRCSeverities[DRCE_CLEARANCE] = RPT_SEVERITY_ERROR;

        m_document.SetText( wxS( "(version 2)\n(rule \"mine\"\n\t(constraint clearance (min 0.2mm)))\n" ) );
    }

    SETTINGS_MANAGER       m_settingsManager;
    std::unique_ptr<BOARD> m_other;
    BOARD                  m_board;
    DRC_RULE_DOCUMENT      m_document;
};


bool hasRule( const DRC_RULE_DOCUMENT& aDocument, const wxString& aName )
{
    return aDocument.GetText().Contains( wxS( "(rule \"" ) + aName + wxS( "\"" ) );
}
} // namespace


BOOST_FIXTURE_TEST_SUITE( DrcRulesImport, IMPORT_FIXTURE )


BOOST_AUTO_TEST_CASE( NoOptionChangesNothing )
{
    const DRC_RULES_IMPORT_RESULT result =
            ImportRulesSettings( *m_other, m_board.GetDesignSettings(), m_document, DRC_RULES_IMPORT_OPTIONS() );

    BOOST_CHECK( !result.isSettingsChanged );
    BOOST_CHECK( !result.isRulesChanged );
    BOOST_CHECK_EQUAL( m_board.GetDesignSettings().m_MinClearance, pcbIUScale.mmToIU( 0.11 ) );
    BOOST_CHECK( hasRule( m_document, wxS( "mine" ) ) );
}


BOOST_AUTO_TEST_CASE( BoardMinimumsAloneTakeTheLimitsAndNothingElse )
{
    DRC_RULES_IMPORT_OPTIONS options;
    options.doesImportBoardMinimums = true;

    const DRC_RULES_IMPORT_RESULT result =
            ImportRulesSettings( *m_other, m_board.GetDesignSettings(), m_document, options );
    const BOARD_DESIGN_SETTINGS& mine = m_board.GetDesignSettings();

    BOOST_CHECK( result.isSettingsChanged );
    BOOST_CHECK( !result.isRulesChanged );
    BOOST_CHECK_EQUAL( mine.m_MinClearance, pcbIUScale.mmToIU( 0.37 ) );
    BOOST_CHECK_EQUAL( mine.m_HoleToHoleMin, pcbIUScale.mmToIU( 0.41 ) );

    // Untouched: mask and paste, severities, rules
    BOOST_CHECK_EQUAL( mine.m_SolderMaskExpansion, pcbIUScale.mmToIU( 0.01 ) );
    BOOST_CHECK_EQUAL( mine.m_DRCSeverities.at( DRCE_CLEARANCE ), RPT_SEVERITY_ERROR );
    BOOST_CHECK( hasRule( m_document, wxS( "mine" ) ) );
}


BOOST_AUTO_TEST_CASE( MaskAndPasteAloneTakeTheMaskAndPasteValues )
{
    DRC_RULES_IMPORT_OPTIONS options;
    options.doesImportMaskAndPaste = true;

    const DRC_RULES_IMPORT_RESULT result =
            ImportRulesSettings( *m_other, m_board.GetDesignSettings(), m_document, options );
    const BOARD_DESIGN_SETTINGS& mine = m_board.GetDesignSettings();

    BOOST_CHECK( result.isSettingsChanged );
    BOOST_CHECK_EQUAL( mine.m_SolderMaskExpansion, pcbIUScale.mmToIU( 0.07 ) );
    BOOST_CHECK_EQUAL( mine.m_SolderPasteMargin, -pcbIUScale.mmToIU( 0.03 ) );

    BOOST_CHECK_EQUAL( mine.m_MinClearance, pcbIUScale.mmToIU( 0.11 ) );
    BOOST_CHECK_EQUAL( mine.m_DRCSeverities.at( DRCE_CLEARANCE ), RPT_SEVERITY_ERROR );
}


BOOST_AUTO_TEST_CASE( SeveritiesAloneTakeTheSeverities )
{
    DRC_RULES_IMPORT_OPTIONS options;
    options.doesImportSeverities = true;

    const DRC_RULES_IMPORT_RESULT result =
            ImportRulesSettings( *m_other, m_board.GetDesignSettings(), m_document, options );
    const BOARD_DESIGN_SETTINGS& mine = m_board.GetDesignSettings();

    BOOST_CHECK( result.isSettingsChanged );
    BOOST_CHECK_EQUAL( mine.m_DRCSeverities.at( DRCE_CLEARANCE ), RPT_SEVERITY_WARNING );

    BOOST_CHECK_EQUAL( mine.m_MinClearance, pcbIUScale.mmToIU( 0.11 ) );
    BOOST_CHECK_EQUAL( mine.m_SolderMaskExpansion, pcbIUScale.mmToIU( 0.01 ) );
}


BOOST_AUTO_TEST_CASE( CustomRulesAloneLoadTheOtherBoardsRulesFile )
{
    DRC_RULES_IMPORT_OPTIONS options;
    options.doesImportCustomRules = true;

    BOOST_REQUIRE( !m_other->GetDesignRulesPath().IsEmpty() );

    const DRC_RULES_IMPORT_RESULT result =
            ImportRulesSettings( *m_other, m_board.GetDesignSettings(), m_document, options );

    BOOST_CHECK( !result.isSettingsChanged );
    BOOST_CHECK( result.isRulesChanged );

    // The other board's rules replace this one's
    BOOST_CHECK( hasRule( m_document, wxS( "NON_CENTER_A" ) ) );
    BOOST_CHECK( !hasRule( m_document, wxS( "mine" ) ) );
    BOOST_CHECK( m_document.IsModified() );

    BOOST_CHECK_EQUAL( m_board.GetDesignSettings().m_MinClearance, pcbIUScale.mmToIU( 0.11 ) );
}


BOOST_AUTO_TEST_SUITE_END()

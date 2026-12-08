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
 * @file
 * Board Setup no longer has the design rules: the PCB Rules and Constraints Editor is the one place they are edited
 * (design section 8, piece R10). These tests keep the pages out of Board Setup's tree and keep every setting that
 * lived on them reachable.
 */

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <algorithm>
#include <set>
#include <vector>

#include <dialogs/dialog_board_setup.h>
#include <dialogs/dialog_pcb_rules.h>
#include <dialogs/panel_setup_constraint_rules.h>
#include <drc/rule_editor/drc_rule_kinds.h>


BOOST_AUTO_TEST_SUITE( BOARD_SETUP_PAGES_TESTS )


namespace
{
bool contains( const std::vector<wxString>& aTitles, const wxString& aTitle )
{
    return std::find( aTitles.begin(), aTitles.end(), aTitle ) != aTitles.end();
}
} // namespace


BOOST_AUTO_TEST_CASE( NoDesignRulesPageIsInBoardSetupsTree )
{
    const std::vector<wxString> boardSetup = DIALOG_BOARD_SETUP::PageTitles();

    // The pages Board Setup had under Design Rules, and the node itself
    std::vector<wxString> removed = { wxS( "Design Rules" ),
                                      wxS( "Constraints" ),
                                      wxS( "Pre-defined Sizes" ),
                                      wxS( "Teardrops" ),
                                      wxS( "Length-tuning Patterns" ),
                                      wxS( "Custom Rules" ),
                                      wxS( "Violation Severity" ),
                                      wxS( "Solder Mask/Paste" ),
                                      wxS( "Clearance" ),
                                      wxS( "Tracks and Vias" ),
                                      wxS( "Holes" ),
                                      wxS( "Silkscreen" ),
                                      wxS( "Mask and Paste" ),
                                      wxS( "High Speed" ),
                                      wxS( "Footprints" ) };

    // And the rule pages the families listed
    for( PANEL_SETUP_CONSTRAINT_RULES::FAMILY family :
         { PANEL_SETUP_CONSTRAINT_RULES::FAMILY::CLEARANCE, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::TRACKS_AND_VIAS,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::HOLES, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::SILKSCREEN,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::SOLDER_MASK, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::HIGH_SPEED,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::FOOTPRINT_RULES } )
    {
        for( const CONSTRAINT_SECTION& section : PANEL_SETUP_CONSTRAINT_RULES::SectionsFor( family ) )
            removed.push_back( section.title );
    }

    for( const wxString& title : removed )
    {
        BOOST_TEST_CONTEXT( title )
        {
            BOOST_CHECK( !contains( boardSetup, title ) );
        }
    }

    // What is not rules stays
    for( const wxString& title :
         { wxS( "Board Stackup" ), wxS( "Physical Stackup" ), wxS( "Defaults" ), wxS( "Formatting" ),
           wxS( "Text Variables" ), wxS( "Net Classes" ), wxS( "Component Classes" ), wxS( "Embedded Files" ) } )
    {
        BOOST_TEST_CONTEXT( title )
        {
            BOOST_CHECK( contains( boardSetup, title ) );
        }
    }

    std::set<wxString> unique( boardSetup.begin(), boardSetup.end() );

    BOOST_CHECK_EQUAL( unique.size(), boardSetup.size() );
}


BOOST_AUTO_TEST_CASE( SettingsOfTheRemovedPagesHaveAHomeInTheEditor )
{
    std::vector<wxString> editorPages;

    for( const auto& [page, title] : DIALOG_PCB_RULES::SettingsPages() )
    {
        BOOST_CHECK( !title.IsEmpty() );
        BOOST_CHECK_EQUAL( DIALOG_PCB_RULES::SettingsPageTitle( page ), title );
        editorPages.push_back( title );
    }

    std::set<wxString> unique( editorPages.begin(), editorPages.end() );

    BOOST_CHECK_EQUAL( unique.size(), editorPages.size() );

    // Constraints (the board minimums), Pre-defined Sizes, Teardrops, Length-tuning Patterns and Solder Mask/Paste
    BOOST_CHECK( contains( editorPages, wxS( "Board Minimums" ) ) );
    BOOST_CHECK( contains( editorPages, wxS( "Pre-defined Sizes" ) ) );
    BOOST_CHECK( contains( editorPages, wxS( "Teardrops" ) ) );
    BOOST_CHECK( contains( editorPages, wxS( "Length-tuning Patterns" ) ) );
    BOOST_CHECK( contains( editorPages, wxS( "Solder Mask/Paste" ) ) );

    // The editor's pages and Board Setup's share no title, so a link names one door
    for( const wxString& title : editorPages )
    {
        BOOST_TEST_CONTEXT( title )
        {
            BOOST_CHECK( !contains( DIALOG_BOARD_SETUP::PageTitles(), title ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( EveryRulePageBoardSetupHadIsAKindOfTheEditor )
{
    for( PANEL_SETUP_CONSTRAINT_RULES::FAMILY family :
         { PANEL_SETUP_CONSTRAINT_RULES::FAMILY::CLEARANCE, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::TRACKS_AND_VIAS,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::HOLES, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::SILKSCREEN,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::SOLDER_MASK, PANEL_SETUP_CONSTRAINT_RULES::FAMILY::HIGH_SPEED,
           PANEL_SETUP_CONSTRAINT_RULES::FAMILY::FOOTPRINT_RULES } )
    {
        for( const CONSTRAINT_SECTION& section : PANEL_SETUP_CONSTRAINT_RULES::SectionsFor( family ) )
        {
            if( !section.ruleType )
                continue;

            BOOST_TEST_CONTEXT( section.title )
            {
                const DRC_RULE_KIND& kind = DRC_RULE_KINDS::ForPanelType( *section.ruleType );

                BOOST_CHECK( std::find( kind.m_panelTypes.begin(), kind.m_panelTypes.end(), *section.ruleType )
                             != kind.m_panelTypes.end() );
            }
        }
    }
}


BOOST_AUTO_TEST_SUITE_END()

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

#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <hotkey_defaults.h>
#include <kicad_manager_menus.h>
#include <key_sequence.h>
#include <tool/actions.h>
#include <tools/kicad_manager_actions.h>

#include "menu_tree_checks.h"

// The project manager's menu tree (#902). There is no test program for the project manager, so this one compiles the
// tree and the manager's actions (qa/tests/common/CMakeLists.txt). The first test pins every entry, in order, with its
// label, its check mark and its action: these are the entries the manager's menus had when they were built by hand,
// each with its label of then and a mnemonic marked in it (and nothing else changed), so a swapped, dropped or
// relabeled entry fails it.

namespace
{
/// The tree as lines: the indent is the depth, then the kind, the label and the registered name of the action.
std::vector<std::string> flatten( const MENU_DEF& aBar )
{
    std::vector<std::string> lines;

    aBar.Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& aPath )
            {
                std::string line( aPath.size() * 2, ' ' );

                if( aNode.IsSeparator() )
                    line += "separator";
                else if( aNode.IsSlot() )
                    line += "slot " + aNode.m_slot + " \"" + aNode.m_label.ToStdString() + "\"";
                else if( aNode.IsSubmenu() )
                    line += "submenu \"" + aNode.m_label.ToStdString() + "\"";
                else
                    line += std::string( aNode.m_isCheck ? "check" : "item" ) + " \"" + aNode.m_label.ToStdString()
                            + "\" " + aNode.m_action->GetName();

                lines.push_back( line );
            } );

    return lines;
}


const std::vector<std::string>& expectedLines()
{
    static const std::vector<std::string> lines = {
        "submenu \"&File\"",
        "  item \"&New Project...\" kicad.Control.newProject",
        "  item \"C&lone Project from Repository...\" kicad.Control.newFromRepository",
        "  item \"Open &Demo Project...\" kicad.Control.openDemoProject",
        "  item \"&Open Project...\" kicad.Control.openProject",
        "  slot open-recent \"Open &Recent\"",
        "  separator",
        "  item \"New &Jobset File...\" kicad.Control.newJobs",
        "  item \"Open Jo&bset File...\" kicad.Control.openJobset",
        "  separator",
        "  item \"&Close Project\" kicad.Control.closeProject",
        "  separator",
        "  item \"Res&tore Project from Local History...\" kicad.Control.restoreLocalHistory",
        "  separator",
        "  item \"Save &As...\" common.Control.saveAs",
        "  item \"Export for Older KiCad &Version...\" common.Control.exportForOlderVersion",
        "  submenu \"&Export\"",
        "    item \"&Altium Designer Project...\" common.Control.exportToAltium",
        "  separator",
        "  slot import-project \"&Import Non-KiCad Project...\"",
        "  separator",
        "  item \"Arc&hive Project...\" kicad.Control.archiveProject",
        "  item \"&Unarchive Project...\" kicad.Control.unarchiveProject",
        "  separator",
        "  slot quit \"Quit\"",
        "submenu \"&Edit\"",
        "  item \"Cu&t\" common.Interactive.cut",
        "  item \"&Copy\" common.Interactive.copy",
        "  item \"&Paste\" common.Interactive.paste",
        "  slot edit-advanced-config \"Edit &Advanced Config...\"",
        "submenu \"&View\"",
        "  submenu \"&Panels\"",
        "    check \"&Local History\" kicad.Control.showLocalHistory",
        "    check \"&Version Control\" common.Control.showGitCommitPane",
        "  separator",
        "  item \"&Refresh\" common.Control.zoomRedraw",
        "  separator",
        "  item \"Open &Text Editor\" kicad.Control.openTextEditor",
#ifdef __APPLE__
        "  item \"Reveal Project in &Finder\" kicad.Control.OpenProjectDirectory",
#else
        "  item \"&Browse Project Files\" kicad.Control.OpenProjectDirectory",
#endif
        "  separator",
        "submenu \"&Tools\"",
        "  item \"&Schematic Editor\" kicad.Control.editSchematic",
        "  item \"S&ymbol Editor\" kicad.Control.editSymbols",
        "  item \"&PCB Editor\" kicad.Control.editPCB",
        "  item \"&Footprint Editor\" kicad.Control.editFootprints",
        "  separator",
        "  item \"&Gerber Viewer\" kicad.Control.viewGerbers",
        "  item \"&Calculator Tools\" kicad.Control.showCalculator",
        "  item \"&Drawing Sheet Editor\" kicad.Control.editDrawingSheet",
        "  item \"Plugin and Content &Manager\" kicad.Control.pluginContentManager",
        "  separator",
        "  slot compare-project-branches \"Compare Project &Branches...\"",
        "  slot edit-local-file \"Edit &Local File...\"",
        "submenu \"&Preferences\"",
        "  item \"Configure &Paths...\" common.SuiteControl.configurePaths",
        "  item \"Manage &Symbol Libraries...\" common.SuiteControl.showSymbolLibTable",
        "  item \"Manage &Footprint Libraries...\" common.SuiteControl.showFootprintLibTable",
        "  item \"Manage &Design Block Libraries...\" common.SuiteControl.showDesignBLockLibTable",
        "  item \"P&references...\" common.SuiteControl.openPreferences",
        "  separator",
        "  slot languages \"Language\"",
    };

    return lines;
}
} // namespace


BOOST_AUTO_TEST_SUITE( KicadManagerMenuTree )

BOOST_AUTO_TEST_CASE( EntriesAreTheOnesTheManagerAlwaysHadInTheirOrder )
{
    std::vector<std::string> actual = flatten( KicadManagerMenuBar() );

    const std::vector<std::string>& expected = expectedLines();

    BOOST_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( OnlyTheGitTheDemoAndTheMacOSEntriesComeAndGo )
{
    // Clone needs git on, Open Demo the stock demos, and the separator at the end of View is there on macOS only, as
    // when the menus were built by hand
    std::vector<std::string> conditional;

    KicadManagerMenuBar().Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                if( aNode.m_isAvailable )
                    conditional.push_back( aNode.IsSeparator() ? std::string( "separator" )
                                                               : aNode.m_action->GetName() );
            } );

    const std::vector<std::string> expected = { "kicad.Control.newFromRepository", "kicad.Control.openDemoProject",
                                                "separator" };

    BOOST_CHECK_EQUAL_COLLECTIONS( conditional.begin(), conditional.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( KicadManagerMenuBar(), 34 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = KicadManagerMenuBar();

    BOOST_CHECK_EQUAL( bar.m_children.size(), 5u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 5 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( EverySlotIsOneTheFrameFills )
{
    std::vector<std::string> slots = KicadManagerMenuBar().Slots();

    BOOST_REQUIRE_EQUAL( slots.size(), 7u );

    for( const std::string& slot : slots )
    {
        BOOST_CHECK_MESSAGE( slot == KICAD_MANAGER_MENU_SLOT::OPEN_RECENT
                                     || slot == KICAD_MANAGER_MENU_SLOT::IMPORT_PROJECT
                                     || slot == KICAD_MANAGER_MENU_SLOT::QUIT
                                     || slot == KICAD_MANAGER_MENU_SLOT::EDIT_ADVANCED_CONFIG
                                     || slot == KICAD_MANAGER_MENU_SLOT::COMPARE_PROJECT_BRANCHES
                                     || slot == KICAD_MANAGER_MENU_SLOT::EDIT_LOCAL_FILE
                                     || slot == KICAD_MANAGER_MENU_SLOT::LANGUAGES,
                             "the frame does not fill the slot " << slot );
    }
}


BOOST_AUTO_TEST_CASE( KeySequencesReachTheEntriesThroughTheirMnemonics )
{
    MENU_DEF bar = KicadManagerMenuBar();

    struct SEQUENCE
    {
        const char*        m_keys;
        const TOOL_ACTION* m_action;
    };

    const std::vector<SEQUENCE> sequences = {
        { "F O", &KICAD_MANAGER_ACTIONS::openProject },
        { "F C", &KICAD_MANAGER_ACTIONS::closeProject },
        { "F E A", &ACTIONS::exportToAltium },
        { "E C", &ACTIONS::copy },
        { "V P L", &KICAD_MANAGER_ACTIONS::showLocalHistory },
        { "V T", &KICAD_MANAGER_ACTIONS::openTextEditor },
        { "T S", &KICAD_MANAGER_ACTIONS::editSchematic },
        { "T Y", &KICAD_MANAGER_ACTIONS::editSymbols },
        { "T P", &KICAD_MANAGER_ACTIONS::editPCB },
    };

    for( const SEQUENCE& sequence : sequences )
    {
        const MENU_DEF* node = MENU_TREE_CHECKS::ResolveSequence( bar, sequence.m_keys );

        BOOST_REQUIRE_MESSAGE( node, "the keys " << sequence.m_keys << " select nothing" );
        BOOST_CHECK_MESSAGE( node->KeyAction() == sequence.m_action,
                             "the keys " << sequence.m_keys << " select \"" << node->m_label.ToStdString() << "\"" );
    }
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenuOnTheKeyTheTableBinds )
{
    MENU_DEF                    bar = KicadManagerMenuBar();
    const DEFAULT_HOTKEY_LAYER& table = BuildDefaultHotKeyLayer();

    // File, Edit, View and Tools: P is Place in the editors (#902)
    BOOST_CHECK_EQUAL( KicadManagerSequenceRoots().size(), 4u );

    for( const auto& [action, mnemonic] : KicadManagerSequenceRoots() )
    {
        BOOST_CHECK_MESSAGE( KEY_SEQUENCE::FindRoot( bar, mnemonic ),
                             "the root " << action->GetName() << " opens no menu" );

        auto binding = table.m_bindings.find( action->GetName() );

        BOOST_REQUIRE_MESSAGE( binding != table.m_bindings.end(), "the root " << action->GetName() << " has no key" );
        BOOST_CHECK_MESSAGE( binding->second.first == static_cast<int>( mnemonic.GetValue() ),
                             "the root " << action->GetName() << " is bound to a key other than its menu's mnemonic" );
    }
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    // Language is in Preferences, which no root opens here: its key works once that menu is open
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::SlotProblems( KicadManagerMenuBar(), KicadManagerSequenceRoots(), 6, 1 ),
            "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

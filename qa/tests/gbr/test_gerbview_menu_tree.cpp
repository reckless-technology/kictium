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

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <gerbview_menus.h>
#include <hotkey_defaults.h>
#include <key_sequence.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tools/gerbview_actions.h>

#include "../common/menu_tree_checks.h"

// The Gerber viewer's menu tree. The first test pins every entry, in order, with its label, its check mark and its
// action: these are the entries the viewer's menus had when they were built by hand, with a mnemonic marked in each
// label (and nothing else changed), so a swapped, dropped or relabeled entry fails it.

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
        "  item \"Open &Autodetected File(s)...\" gbr.Control.openAutodetected",
        "  item \"Open &Gerber Plot File(s)...\" gbr.Control.openGerber",
        "  slot open-recent-gerber \"Open &Recent Gerber File\"",
        "  item \"Open &Excellon Drill File(s)...\" gbr.Control.openDrillFile",
        "  slot open-recent-drill \"Open Recent &Drill File\"",
        "  item \"Open Gerber &Job File...\" gbr.Control.openJobFile",
        "  slot open-recent-job \"Open Recent Jo&b File\"",
        "  item \"Open &Zip Archive File...\" gbr.Control.openZipFile",
        "  slot open-recent-zip \"Open Recent Z&ip File\"",
        "  separator",
        "  item \"&Clear All Layers\" gbr.Control.clearAllLayers",
        "  item \"Re&load All Layers\" gbr.Control.reloadAllLayers",
        "  separator",
        "  item \"E&xport to PCB Editor...\" gbr.Control.exportToPcbnew",
        "  separator",
        "  item \"&Print...\" common.Control.print",
        "  separator",
        "  slot exit \"Quit\"",
        "submenu \"&View\"",
        "  item \"&Zoom In\" common.Control.zoomInCenter",
        "  item \"Zoom &Out\" common.Control.zoomOutCenter",
        "  item \"Zoom to &Fit\" common.Control.zoomFitScreen",
        "  item \"Zoom to &Selection Area\" common.Control.zoomTool",
        "  item \"&Refresh\" common.Control.zoomRedraw",
        "  separator",
        "  check \"Show &Grid\" common.Control.toggleGrid",
        "  check \"&Polar Coordinates\" common.Control.togglePolarCoords",
        "  separator",
        "  submenu \"&Units\"",
        "    check \"&Inches\" common.Control.imperialUnits",
        "    check \"&Mils\" common.Control.mils",
        "    check \"Mi&llimeters\" common.Control.metricUnits",
        "  separator",
        "  check \"Sketch Fl&ashed Items\" gbr.Control.flashedDisplayOutlines",
        "  check \"Ske&tch Lines\" gbr.Control.linesDisplayOutlines",
        "  check \"Sketch Pol&ygons\" gbr.Control.polygonsDisplayOutlines",
        "  check \"Show &DCodes\" gbr.Control.dcodeDisplay",
        "  check \"Ghost &Negative Objects\" gbr.Control.negativeObjectDisplay",
        "  check \"Show with Forced Opacity &Mode\" gbr.Control.toggleForceOpacityMode",
        "  check \"Show in &XOR Mode\" gbr.Control.toggleXORMode",
        "  check \"Flip Gerber &View\" gbr.Control.flipGerberView",
        "  submenu \"&Inactive Layer View Mode\"",
        "    check \"Show Inactive Layers &Normally\" gbr.Control.showInactiveLayers",
        "    check \"&Dim Inactive Layers\" gbr.Control.dimInactiveLayers",
        "    check \"&Hide Inactive Layers\" gbr.Control.hideInactiveLayers",
        "  separator",
        "  check \"Show &Layers Manager\" gbr.Control.toggleLayerManager",
        "submenu \"&Tools\"",
        "  item \"List &DCodes...\" gbr.Inspection.showDCodes",
        "  item \"Show &Source...\" gbr.Inspection.showSource",
        "  item \"&Measure Tool\" common.Interactive.measureTool",
        "  separator",
        "  item \"&Clear Current Layer...\" gbr.Control.clearLayer",
        "submenu \"&Preferences\"",
        "  item \"&Preferences...\" common.SuiteControl.openPreferences",
        "  separator",
        "  slot languages \"Language\"",
    };

    return lines;
}
} // namespace


BOOST_AUTO_TEST_SUITE( GerbviewMenuTree )

BOOST_AUTO_TEST_CASE( EntriesAreTheOnesTheViewerAlwaysHadInTheirOrder )
{
    std::vector<std::string> actual = flatten( GerbviewMenuBar() );

    const std::vector<std::string>& expected = expectedLines();

    BOOST_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( OnlyMacOSHasTheSeparatorBeforeUnits )
{
    size_t unavailable = 0;

    GerbviewMenuBar().Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                if( !aNode.IsAvailable() )
                {
                    BOOST_CHECK( aNode.IsSeparator() );
                    ++unavailable;
                }
            } );

    BOOST_CHECK_EQUAL( unavailable, MENU_DEF::IsNotMacOS() ? 1u : 0u );
}


BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_DEF bar = GerbviewMenuBar();

    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( bar, 35 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = GerbviewMenuBar();

    BOOST_CHECK_EQUAL( bar.m_children.size(), 4u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 4 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( EverySlotIsOneTheFrameFills )
{
    std::vector<std::string> slots = GerbviewMenuBar().Slots();

    BOOST_REQUIRE_EQUAL( slots.size(), 6u );

    for( const std::string& slot : slots )
    {
        BOOST_CHECK_MESSAGE(
                slot == GERBVIEW_MENU_SLOT::OPEN_RECENT_GERBER || slot == GERBVIEW_MENU_SLOT::OPEN_RECENT_DRILL
                        || slot == GERBVIEW_MENU_SLOT::OPEN_RECENT_JOB || slot == GERBVIEW_MENU_SLOT::OPEN_RECENT_ZIP
                        || slot == GERBVIEW_MENU_SLOT::EXIT || slot == GERBVIEW_MENU_SLOT::LANGUAGES,
                "the frame does not fill the slot " << slot );
    }
}


BOOST_AUTO_TEST_CASE( KeySequencesReachTheEntriesThroughTheirMnemonics )
{
    MENU_DEF bar = GerbviewMenuBar();

    struct SEQUENCE
    {
        const char*        m_keys;
        const TOOL_ACTION* m_action;
    };

    const std::vector<SEQUENCE> sequences = {
        { "F A", &GERBVIEW_ACTIONS::openAutodetected },
        { "F X", &GERBVIEW_ACTIONS::exportToPcbnew },
        { "F P", &ACTIONS::print },
        { "V U M", &ACTIONS::milsUnits },
        { "V I H", &GERBVIEW_ACTIONS::hideInactiveLayers },
        { "V L", &GERBVIEW_ACTIONS::toggleLayerManager },
        { "T D", &GERBVIEW_ACTIONS::showDCodes },
        { "T C", &GERBVIEW_ACTIONS::clearLayer },
    };

    for( const SEQUENCE& sequence : sequences )
    {
        const MENU_DEF* node = MENU_TREE_CHECKS::ResolveSequence( bar, sequence.m_keys );

        BOOST_REQUIRE_MESSAGE( node, "the keys " << sequence.m_keys << " select nothing" );
        BOOST_CHECK_MESSAGE( node->KeyAction() == sequence.m_action,
                             "the keys " << sequence.m_keys << " select \"" << node->m_label.ToStdString() << "\"" );
    }
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenu )
{
    MENU_DEF bar = GerbviewMenuBar();

    BOOST_CHECK_EQUAL( GerbviewSequenceRoots().size(), 3u );

    for( const auto& [action, mnemonic] : GerbviewSequenceRoots() )
    {
        BOOST_CHECK_MESSAGE( KEY_SEQUENCE::FindRoot( bar, mnemonic ),
                             "the root " << action->GetName() << " opens no menu" );
    }
}


BOOST_AUTO_TEST_CASE( PAndDAreTheViewersOwnKeysAndItsRootsKeepTheirs )
{
    // The viewer has no Place or Design root, so P and D go on to its own actions (#938), and F, V and T still open
    // their menus on the keys the table binds
    const DEFAULT_HOTKEY_LAYER& table = BuildDefaultHotKeyLayer();

    auto keys = [&]( const TOOL_ACTION& aAction )
    {
        return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), table, HOTKEY_BINDING_MAP(),
                                              "gbr." );
    };

    BOOST_CHECK_EQUAL( keys( GERBVIEW_ACTIONS::polygonsDisplayOutlines ).first, static_cast<int>( 'P' ) );
    BOOST_CHECK_EQUAL( keys( GERBVIEW_ACTIONS::dcodeDisplay ).first, static_cast<int>( 'D' ) );

    MENU_DEF bar = GerbviewMenuBar();

    for( const auto& [action, mnemonic] : GerbviewSequenceRoots() )
    {
        BOOST_CHECK_MESSAGE( action != &ACTIONS::sequencePlace && action != &ACTIONS::sequenceDesign,
                             "the viewer has the root " << action->GetName() << ", which would take its own key" );
        BOOST_CHECK_MESSAGE( KEY_SEQUENCE::FindRoot( bar, mnemonic ),
                             "the root " << action->GetName() << " opens no menu" );
        BOOST_CHECK_MESSAGE( keys( *action ).first == static_cast<int>( mnemonic.GetValue() ),
                             "the root " << action->GetName() << " is not on its menu's mnemonic" );
    }
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    // Language is in Preferences, which no root opens here: its key works once that menu is open
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::SlotProblems( GerbviewMenuBar(), GerbviewSequenceRoots(), 5, 1 ),
            "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

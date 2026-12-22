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

#include <map>
#include <string>
#include <vector>

#include <boost/test/unit_test.hpp>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <hotkey_defaults.h>
#include <interaction/simulator_menus.h>
#include <key_sequence.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tools/sch_actions.h>

#include "../common/menu_tree_checks.h"

// The simulator's menu tree (#901). The first test pins every entry, in order, with its label, its check mark and its
// action: these are the entries the simulator's menus had when they were built by hand, each with its action's label
// and a mnemonic marked in it (and nothing else changed), so a swapped, dropped or relabeled entry fails it.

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
        "  item \"&New Analysis Tab...\" sch.Simulation.newAnalysisTab",
        "  separator",
        "  item \"&Open Workbook...\" sch.Simulation.openWorkbook",
        "  item \"&Save Workbook\" sch.Simulation.saveWorkbook",
        "  item \"Save Workbook &As...\" sch.Simulation.saveWorkbookAs",
        "  separator",
        "  item \"Export Current Plot as &PNG...\" sch.Simulator.exportPNG",
        "  item \"Export Current Plot as &CSV...\" sch.Simulator.exportCSV",
        "  separator",
        "  item \"Export Current Plot to Clip&board\" sch.Simulator.exportToClipboard",
        "  item \"Export Current Plot to Sc&hematic\" sch.Simulator.exportPlotToSchematic",
        "  separator",
        "  slot close \"Close\"",
        "submenu \"&View\"",
        "  check \"Show Simulation Side &Panel\" sch.Simulator.toggleSimSidePanel",
        "  check \"Show Simulation &Console Panel\" sch.Simulator.toggleSimConsole",
        "  separator",
        "  item \"&Undo Last Zoom\" common.Control.undoZoom",
        "  item \"&Redo Last Zoom\" common.Control.redoZoom",
        "  separator",
        "  item \"&Zoom In\" common.Control.zoomInCenter",
        "  item \"Zoom &Out\" common.Control.zoomOutCenter",
        "  item \"Zoom In &Horizontally\" common.Control.zoomInHorizontally",
        "  item \"Zoom Out Horizontall&y\" common.Control.zoomOutHorizontally",
        "  item \"Zoom In &Vertically\" common.Control.zoomInVertically",
        "  item \"Zoom Out Ver&tically\" common.Control.zoomOutVertically",
        "  item \"Zoom to &Fit\" common.Control.zoomFitScreen",
        "  separator",
        "  check \"Show &Grid\" common.Control.toggleGrid",
        "  check \"Show &Legend\" sch.Simulator.toggleLegend",
        "  check \"&Dotted Current/Phase\" sch.Simulator.toggleDottedSecondary",
        "  check \"&Smith Chart\" sch.Simulator.toggleSmithChart",
        "  check \"Dar&k Mode Plots\" sch.Simulator.toggleDarkModePlots",
        "  check \"Tr&ack Cursor\" sch.Simulator.toggleTrackCursor",
        "submenu \"&Simulation\"",
        "  item \"&New Analysis Tab...\" sch.Simulation.newAnalysisTab",
        "  item \"&Edit Analysis Tab...\" sch.Simulation.simAnalysisProperties",
        "  item \"&Run Simulation\" sch.Simulation.runSimulation",
        "  separator",
        "  item \"&Probe Schematic...\" sch.Simulation.probe",
        "  item \"Add &Tuned Value...\" sch.Simulation.tune",
        "  separator",
        "  item \"&User-defined Signals...\" sch.Simulation.editUserDefinedSignals",
        "  item \"Show &SPICE Netlist\" sch.Simulation.showNetlist",
        "submenu \"&Preferences\"",
        "  item \"&Preferences...\" common.SuiteControl.openPreferences",
        "  separator",
        "  slot languages \"Language\"",
    };

    return lines;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SimulatorMenuTree )

BOOST_AUTO_TEST_CASE( EntriesAreTheOnesTheSimulatorAlwaysHadInTheirOrder )
{
    std::vector<std::string> actual = flatten( SimulatorMenuBar() );

    const std::vector<std::string>& expected = expectedLines();

    BOOST_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
}


BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( SimulatorMenuBar(), 31 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = SimulatorMenuBar();

    BOOST_CHECK_EQUAL( bar.m_children.size(), 4u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 4 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( EverySlotIsOneTheFrameFills )
{
    std::vector<std::string> slots = SimulatorMenuBar().Slots();

    BOOST_REQUIRE_EQUAL( slots.size(), 2u );

    for( const std::string& slot : slots )
    {
        BOOST_CHECK_MESSAGE( slot == SIMULATOR_MENU_SLOT::CLOSE || slot == SIMULATOR_MENU_SLOT::LANGUAGES,
                             "the frame does not fill the slot " << slot );
    }
}


BOOST_AUTO_TEST_CASE( KeySequencesReachTheEntriesThroughTheirMnemonics )
{
    MENU_DEF bar = SimulatorMenuBar();

    struct SEQUENCE
    {
        const char*        m_keys;
        const TOOL_ACTION* m_action;
    };

    const std::vector<SEQUENCE> sequences = {
        { "F O", &SCH_ACTIONS::openWorkbook },          { "F A", &SCH_ACTIONS::saveWorkbookAs },
        { "F H", &SCH_ACTIONS::exportPlotToSchematic }, { "V F", &ACTIONS::zoomFitScreen },
        { "V Y", &ACTIONS::zoomOutHorizontally },       { "V L", &SCH_ACTIONS::toggleLegend },
        { "V A", &SCH_ACTIONS::toggleTrackCursor },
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
    MENU_DEF                    bar = SimulatorMenuBar();
    const DEFAULT_HOTKEY_LAYER& table = BuildDefaultHotKeyLayer();

    // File and View only: S and P are Select and Place in the editors (#901)
    BOOST_CHECK_EQUAL( SimulatorSequenceRoots().size(), 2u );

    for( const auto& [action, mnemonic] : SimulatorSequenceRoots() )
    {
        BOOST_CHECK_MESSAGE( KEY_SEQUENCE::FindRoot( bar, mnemonic ),
                             "the root " << action->GetName() << " opens no menu" );

        auto binding = table.m_bindings.find( action->GetName() );

        BOOST_REQUIRE_MESSAGE( binding != table.m_bindings.end(), "the root " << action->GetName() << " has no key" );
        BOOST_CHECK_MESSAGE( binding->second.first == static_cast<int>( mnemonic.GetValue() ),
                             "the root " << action->GetName() << " is bound to a key other than its menu's mnemonic" );
    }
}


BOOST_AUTO_TEST_CASE( RRunsTheSimulationAndStaysTheReportsRoot )
{
    // The simulator has no Reports root, so R goes on to Run Simulation there (#938); the editors keep R for Reports.
    // Resolution is the same in every frame of the program, so both actions hold R
    const DEFAULT_HOTKEY_LAYER& table = BuildDefaultHotKeyLayer();

    auto keys = [&]( const TOOL_ACTION& aAction )
    {
        return ACTION_MANAGER::ResolveHotKey( aAction, std::map<std::string, int>(), table, HOTKEY_BINDING_MAP(),
                                              "sch." );
    };

    BOOST_CHECK_EQUAL( keys( SCH_ACTIONS::runSimulation ).first, static_cast<int>( 'R' ) );
    BOOST_CHECK_EQUAL( keys( ACTIONS::sequenceReports ).first, static_cast<int>( 'R' ) );

    bool hasReportsRoot = false;

    for( const auto& [action, mnemonic] : SimulatorSequenceRoots() )
        hasReportsRoot = hasReportsRoot || action == &ACTIONS::sequenceReports;

    BOOST_CHECK_MESSAGE( !hasReportsRoot, "the simulator has a Reports root, which would take R from the run" );
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    // Language is in Preferences, which no root opens here: its key works once that menu is open
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::SlotProblems( SimulatorMenuBar(), SimulatorSequenceRoots(), 1, 1 ),
            "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

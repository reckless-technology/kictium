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

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <hotkey_defaults.h>
#include <interaction/symbol_menus.h>
#include <key_sequence.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <tools/sch_actions.h>

#include "../common/menu_tree_checks.h"

// The symbol editor's menu tree (Altium-style note, 5.4 and 5.21): the menu bar of Altium's SchLib editor, as captured,
// and the Tools entries KiCad can do. The rows are the keys of the entries, carried by hand.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P P", "sch.SymbolDrawing.placeSymbolPin", true },
        { "P T", "sch.SymbolDrawing.placeSymbolText", true },
        { "P F", "sch.SymbolDrawing.drawSymbolTextBox", true },
        { "P D L", "sch.SymbolDrawing.drawSymbolLines", true },
        { "P D R", "sch.InteractiveDrawing.drawRectangle", true },
        { "P D A", "sch.InteractiveDrawing.drawArc", true },
        { "P D U", "sch.InteractiveDrawing.drawCircle", true },
        { "P D Y", "sch.SymbolDrawing.drawSymbolPolygon", true },
        { "P H", "sch.SymbolDrawing.placeSymbolAnchor", true },
        { "E D", "common.Interactive.deleteTool", true },
        { "M M", "sch.InteractiveMove.move", true },
        { "M S", "sch.InteractiveMove.move", true },
        { "M E", "sch.InteractiveEdit.rotateCCW", true },
        { "M H", "sch.InteractiveEdit.mirrorH", true },
        { "S A", "common.Interactive.selectAll", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "E F", "common.Interactive.find", true },
        { "E A", "sch.InteractiveEdit.pinTable", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V S", "common.Control.fullScreen", true },
        { "V U", "common.Control.toggleUnits", true },
        { "V L P", "sch.SymbolLibraryControl.showHiddenPins", true },
        { "V P S", "sch.SymbolLibraryControl.showSchLibraryPanel", true },
        { "V P E", "sch.SymbolLibraryControl.showSymbolModelsPanel", true },
        { "C C", "sch.InspectionTool.checkSymbol", true },
        { "C L", "common.SuiteControl.showSymbolLibTable", true },
        { "T N", "sch.SymbolLibraryControl.newSymbol", true },
        { "T C", "sch.SymbolLibraryControl.saveSymbolCopyAs", true },
        { "T R", "sch.SymbolLibraryControl.deleteSymbol", true },
        { "T W", "sch.SymbolLibraryControl.newSymbolUnit", true },
        { "T V", "sch.SymbolLibraryControl.removeSymbolUnit", true },
        { "T O N", "sch.InteractiveEdit.toggleDeMorgan", true },
        { "T U", "sch.SymbolLibraryControl.updateSchematicsFromSymbol", true },
        { "T D", "sch.SymbolLibraryControl.deriveFromExistingSymbol", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "R D", "common.Control.showDatasheet", true },
        { "F S", "common.Control.save", true },
        { "F L", "common.Control.saveAll", true },
        { "F P", "sch.InteractiveEdit.symbolProperties", true },
        { "Z I", "common.Control.zoomIn", true },
    };

    return rows;
}


/// The labels of a menu's entries without their mnemonic marks, separators and key-only entries left out
std::vector<wxString> labelsOf( const MENU_DEF& aMenu )
{
    std::vector<wxString> labels;

    for( const MENU_DEF& child : aMenu.m_children )
    {
        if( child.IsSeparator() || child.m_isKeyOnly )
            continue;

        wxString label = child.m_label;

        label.Replace( wxS( "&" ), wxEmptyString );
        labels.push_back( label );
    }

    return labels;
}


const MENU_DEF* menuNamed( const MENU_DEF& aBar, const wxString& aName )
{
    for( const MENU_DEF& menu : aBar.m_children )
    {
        wxString label = menu.m_label;

        label.Replace( wxS( "&" ), wxEmptyString );

        if( label == aName )
            return &menu;
    }

    return nullptr;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SymbolMenuTree )


BOOST_AUTO_TEST_CASE( TheBarIsTheSchematicEditorsWithNoDesignAndNoSimulate )
{
    MENU_DEF bar = SymbolMenuBar();

    // the frame adds Help, so the tree ends at Window (the zoom popup is for the keys only)
    std::vector<wxString> menus = labelsOf( bar );
    std::vector<wxString> expected = { wxS( "File" ),  wxS( "Edit" ),  wxS( "View" ),    wxS( "Project" ),
                                       wxS( "Place" ), wxS( "Tools" ), wxS( "Reports" ), wxS( "Window" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( menus.begin(), menus.end(), expected.begin(), expected.end() );
    BOOST_CHECK( menuNamed( bar, wxS( "Design" ) ) == nullptr );
    BOOST_CHECK( menuNamed( bar, wxS( "Simulate" ) ) == nullptr );
}


BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_DEF bar = SymbolMenuBar();

    BOOST_CHECK_GE( bar.Actions().size(), 80u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( bar, 80 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = SymbolMenuBar();

    BOOST_CHECK_EQUAL( bar.m_children.size(), 9u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::MnemonicProblems( bar, 9 ),
                                        "a menu has entries that share a mnemonic, or a menu has none" );
}


BOOST_AUTO_TEST_CASE( ThePlaceMenuHasDrawingItemsAndPinsOnly )
{
    MENU_DEF        bar = SymbolMenuBar();
    const MENU_DEF* place = menuNamed( bar, wxS( "Place" ) );

    BOOST_REQUIRE( place );

    // no wires, buses, labels, ports or sheets: those are the schematic editor's
    for( const TOOL_ACTION* schematicOnly :
         { &SCH_ACTIONS::drawWire, &SCH_ACTIONS::drawBus, &SCH_ACTIONS::placeLabel, &SCH_ACTIONS::placeHierLabel,
           &SCH_ACTIONS::placeGlobalLabel, &SCH_ACTIONS::placePower, &SCH_ACTIONS::drawSheet,
           &SCH_ACTIONS::placeSymbol } )
    {
        BOOST_CHECK_MESSAGE( !place->Contains( *schematicOnly ), schematicOnly->GetName() << " is in Place" );
    }

    BOOST_CHECK( place->Contains( SCH_ACTIONS::placeSymbolPin ) );
}


BOOST_AUTO_TEST_CASE( TheToolsMenuHasAltiumsEntriesThatKiCadCanDoInTheirOrder )
{
    MENU_DEF        bar = SymbolMenuBar();
    const MENU_DEF* tools = menuNamed( bar, wxS( "Tools" ) );

    BOOST_REQUIRE( tools );

    std::vector<std::string> names;

    for( const MENU_DEF& child : tools->m_children )
    {
        if( child.IsAction() )
            names.push_back( child.m_action->GetName() );
        else if( child.IsSubmenu() )
            names.push_back( "(submenu)" );
    }

    const std::vector<std::string> expected = {
        "sch.SymbolLibraryControl.newSymbol",                  // New Component
        "sch.SymbolLibraryControl.saveSymbolCopyAs",           // Copy Component
        "sch.SymbolLibraryControl.deleteSymbol",               // Remove Component
        "sch.SymbolLibraryControl.newSymbolUnit",              // New Part
        "sch.SymbolLibraryControl.removeSymbolUnit",           // Remove Part
        "(submenu)",                                           // Mode
        "sch.SymbolLibraryControl.updateSchematicsFromSymbol", // Update Schematics
    };

    BOOST_REQUIRE_GE( names.size(), expected.size() );

    for( size_t ii = 0; ii < expected.size(); ++ii )
        BOOST_CHECK_EQUAL( names[ii], expected[ii] );
}


BOOST_AUTO_TEST_CASE( TheToolsLabelsAreAltiums )
{
    MENU_DEF              bar = SymbolMenuBar();
    std::vector<wxString> labels = labelsOf( *menuNamed( bar, wxS( "Tools" ) ) );

    for( const wxString& wanted :
         { wxS( "New Component..." ), wxS( "Copy Component..." ), wxS( "Remove Component" ), wxS( "New Part" ),
           wxS( "Remove Part" ), wxS( "Mode" ), wxS( "Update Schematics" ) } )
    {
        BOOST_CHECK_MESSAGE( std::find( labels.begin(), labels.end(), wanted ) != labels.end(),
                             "Tools has no entry " << wanted );
    }
}


BOOST_AUTO_TEST_CASE( TheEntriesWithNoKiCadCounterpartAreOnTheListOfOmissionsWithAReason )
{
    MENU_DEF bar = SymbolMenuBar();

    BOOST_CHECK( !SymbolMenuOmissions().empty() );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::DisappearanceProblems( bar, SymbolMenuOmissions(), tableRows() ),
            "a row is lost, or its keys do not select its action" );

    for( const MENU_OMISSION& omission : SymbolMenuOmissions() )
        BOOST_CHECK_MESSAGE( omission.m_reason && *omission.m_reason, omission.m_sequence << " has no reason" );
}


BOOST_AUTO_TEST_CASE( EverySequenceRunsItsActionWhenTyped )
{
    MENU_DEF bar = SymbolMenuBar();

    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SequenceProblems( bar, SymbolSequenceRoots(), tableRows() ),
                                        "a sequence does not run the action it names" );
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenuAndIsBoundToItsLetterInTheProfileTable )
{
    MENU_DEF bar = SymbolMenuBar();

    BOOST_CHECK_EQUAL( SymbolSequenceRoots().size(), 11u );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::RootProblems( bar, SymbolSequenceRoots(), BuildDefaultHotKeyLayer(), tableRows() ),
            "a root is not registered, opens no menu, or is not bound to its letter" );
}


BOOST_AUTO_TEST_CASE( TheMenusAreTheOnesTheEditorHadBeforeAndNothingIsLost )
{
    MENU_DEF bar = SymbolMenuBar();

    // Every action the symbol editor's old, stock menu bar had is still reachable
    const std::vector<const TOOL_ACTION*> before = {
        &ACTIONS::newLibrary,
        &ACTIONS::addLibrary,
        &SCH_ACTIONS::saveLibraryAs,
        &SCH_ACTIONS::newSymbol,
        &SCH_ACTIONS::editLibSymbolWithLibEdit,
        &ACTIONS::save,
        &SCH_ACTIONS::saveSymbolAs,
        &SCH_ACTIONS::saveSymbolCopyAs,
        &ACTIONS::saveAll,
        &ACTIONS::revert,
        &SCH_ACTIONS::importSymbol,
        &SCH_ACTIONS::importGraphics,
        &SCH_ACTIONS::exportSymbol,
        &SCH_ACTIONS::exportSymbolView,
        &SCH_ACTIONS::exportSymbolAsSVG,
        &ACTIONS::exportForOlderVersion,
        &ACTIONS::exportToAltium,
        &SCH_ACTIONS::compareLibraryWithFile,
        &SCH_ACTIONS::symbolProperties,
        &ACTIONS::undo,
        &ACTIONS::redo,
        &ACTIONS::cut,
        &ACTIONS::copy,
        &ACTIONS::copyAsText,
        &ACTIONS::paste,
        &ACTIONS::doDelete,
        &ACTIONS::duplicate,
        &ACTIONS::selectAll,
        &ACTIONS::unselectAll,
        &ACTIONS::find,
        &ACTIONS::findAndReplace,
        &SCH_ACTIONS::pinTable,
        &SCH_ACTIONS::editSymbolPinMaps,
        &SCH_ACTIONS::updateSymbolFields,
        &ACTIONS::showProperties,
        &ACTIONS::showLibraryTree,
        &ACTIONS::showSymbolBrowser,
        &ACTIONS::zoomInCenter,
        &ACTIONS::zoomOutCenter,
        &ACTIONS::zoomFitScreen,
        &ACTIONS::zoomTool,
        &ACTIONS::zoomRedraw,
        &SCH_ACTIONS::showHiddenPins,
        &SCH_ACTIONS::showHiddenFields,
        &SCH_ACTIONS::togglePinAltIcons,
        &SCH_ACTIONS::nextSymbolTab,
        &SCH_ACTIONS::prevSymbolTab,
        &SCH_ACTIONS::closeSymbolTab,
        &SCH_ACTIONS::placeSymbolPin,
        &SCH_ACTIONS::placeSymbolText,
        &SCH_ACTIONS::drawSymbolTextBox,
        &SCH_ACTIONS::drawRectangle,
        &SCH_ACTIONS::drawCircle,
        &SCH_ACTIONS::drawEllipse,
        &SCH_ACTIONS::drawEllipseArc,
        &SCH_ACTIONS::drawArc,
        &SCH_ACTIONS::drawBezier,
        &SCH_ACTIONS::drawSymbolLines,
        &SCH_ACTIONS::drawSymbolPolygon,
        &ACTIONS::showDatasheet,
        &SCH_ACTIONS::checkSymbol,
        &ACTIONS::configurePaths,
        &ACTIONS::showSymbolLibTable,
        &ACTIONS::openPreferences,
    };

    for( const TOOL_ACTION* action : before )
        BOOST_CHECK_MESSAGE( bar.Contains( *action ), action->GetName() << " is not in the symbol editor's tree" );
}

BOOST_AUTO_TEST_SUITE_END()

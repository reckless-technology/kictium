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

// The symbol editor's menu tree (Altium-style note, #menus-as-data and #symbol-editor): the menu bar of Altium's SchLib
// editor, as captured, and the Tools entries KiCad can do. The rows are the keys of the entries, carried by hand.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P P", "sch.SymbolDrawing.placeSymbolPin", true },
        { "P A", "sch.InteractiveDrawing.drawArc", true },
        { "P U", "sch.InteractiveDrawing.drawCircle", true },
        { "P I", "sch.InteractiveDrawing.drawEllipseArc", true },
        { "P E", "sch.InteractiveDrawing.drawEllipse", true },
        { "P L", "sch.SymbolDrawing.drawSymbolLines", true },
        { "P R", "sch.InteractiveDrawing.drawRectangle", true },
        { "P O", "sch.InteractiveDrawing.drawRoundRectangle", true },
        { "P Y", "sch.SymbolDrawing.drawSymbolPolygon", true },
        { "P B", "sch.InteractiveDrawing.drawBezier", true },
        { "P T", "sch.SymbolDrawing.placeSymbolText", true },
        { "P F", "sch.SymbolDrawing.drawSymbolTextBox", true },
        { "P H", "sch.SymbolDrawing.placeSymbolAnchor", true },
        { "E U", "common.Interactive.undo", true },
        { "E R", "common.Interactive.redo", true },
        { "E T", "common.Interactive.cut", true },
        { "E C", "common.Interactive.copy", true },
        { "E E", "common.Interactive.copyAsText", true },
        { "E P", "common.Interactive.paste", true },
        { "E F", "common.Interactive.find", true },
        { "E A", "common.Interactive.findAndReplace", true },
        { "E D", "common.Interactive.deleteTool", true },
        { "E O", "common.Interactive.delete", true },
        { "E L", "common.Interactive.duplicate", true },
        { "E I", "sch.InteractiveEdit.pinTable", true },
        { "M M", "sch.InteractiveMove.move", true },
        { "M S", "sch.InteractiveMove.move", true },
        { "M E", "sch.InteractiveEdit.rotateCCW", true },
        { "M L", "sch.InteractiveEdit.rotateCW", true },
        { "M H", "sch.InteractiveEdit.mirrorH", true },
        { "M V", "sch.InteractiveEdit.mirrorV", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S A", "common.Interactive.selectAll", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V I", "common.Control.zoomIn", true },
        { "V O", "common.Control.zoomOut", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V S", "common.Control.fullScreen", true },
        { "V K S", "sch.SymbolLibraryControl.showSchLibraryPanel", true },
        { "V K E", "sch.SymbolLibraryControl.showSymbolModelsPanel", true },
        { "V G G", "common.Control.gridNext", true },
        { "V G R", "common.Control.gridPrev", true },
        { "V G V", "common.Control.toggleGrid", true },
        { "V G S", "common.Control.editGrids", true },
        { "V U", "common.Control.toggleUnits", true },
        { "V H", "sch.SymbolLibraryControl.showHiddenPins", true },
        { "V L F", "sch.SymbolLibraryControl.showHiddenFields", true },
        { "C L", "common.SuiteControl.showSymbolLibTable", true },
        { "T C", "sch.SymbolLibraryControl.newSymbol", true },
        { "T B", "sch.SymbolLibraryControl.showSymbolWizard", true },
        { "T R", "sch.SymbolLibraryControl.deleteSymbol", true },
        { "T Y", "sch.SymbolLibraryControl.copySymbolToLibrary", true },
        { "T M", "sch.SymbolLibraryControl.moveSymbolToLibrary", true },
        { "T W", "sch.SymbolLibraryControl.newSymbolUnit", true },
        { "T T", "sch.SymbolLibraryControl.removeSymbolUnit", true },
        { "T E P", "sch.SymbolLibraryControl.previousBodyStyle", true },
        { "T E N", "sch.InteractiveEdit.toggleDeMorgan", true },
        { "T A", "sch.SymbolLibraryControl.showModelManager", true },
        { "T E R", "sch.SymbolLibraryControl.renameBodyStyle", true },
        { "T E A", "sch.SymbolLibraryControl.addBodyStyle", true },
        { "T E M", "sch.SymbolLibraryControl.removeBodyStyle", true },
        { "T U", "sch.SymbolLibraryControl.updateSchematicsFromSymbol", true },
        { "T D", "sch.SymbolLibraryControl.showLibraryOptions", true },
        { "T V", "sch.SymbolLibraryControl.deriveFromExistingSymbol", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "R R", "sch.InspectionTool.checkSymbol", true },
        { "R D", "common.Control.showDatasheet", true },
        { "D", "common.Control.showDatasheet", true },
        { "F N", "common.Control.newLibrary", true },
        { "F B", "common.Control.addLibrary", true },
        { "F S", "common.Control.save", true },
        { "F A", "sch.SymbolLibraryControl.saveSymbolAs", true },
        { "F Y", "sch.SymbolLibraryControl.saveSymbolCopyAs", true },
        { "F L", "common.Control.saveAll", true },
        { "F R", "sch.SymbolLibraryControl.saveLibraryAs", true },
        { "F V", "common.Control.revert", true },
        { "F I S", "sch.SymbolLibraryControl.importSymbol", true },
        { "F E S", "sch.SymbolLibraryControl.exportSymbol", true },
        { "F D", "sch.EditorControl.editLibSymbolWithSymbolEditor", true },
        { "F P", "sch.InteractiveEdit.symbolProperties", true },
        { "F M", "sch.SymbolLibraryControl.CompareLibraryWithFile", true },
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

    // Eight menus, the zoom popup and the Show Datasheet entry the Design root's D runs (#952)
    BOOST_CHECK_EQUAL( bar.m_children.size(), 10u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 10 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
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

    // flat, as Altium's: every drawing tool is an entry of Place itself, in no submenu
    for( const MENU_DEF& child : place->m_children )
        BOOST_CHECK_MESSAGE( !child.IsSubmenu(), "Place has the submenu " << child.m_label.ToStdString() );

    for( const TOOL_ACTION* drawing :
         { &SCH_ACTIONS::drawArc, &SCH_ACTIONS::drawCircle, &SCH_ACTIONS::drawEllipseArc, &SCH_ACTIONS::drawEllipse,
           &SCH_ACTIONS::drawSymbolLines, &SCH_ACTIONS::drawRectangle, &SCH_ACTIONS::drawRoundRectangle,
           &SCH_ACTIONS::drawSymbolPolygon, &SCH_ACTIONS::drawBezier, &SCH_ACTIONS::placeSymbolText,
           &SCH_ACTIONS::drawSymbolTextBox } )
    {
        bool isListed = std::any_of( place->m_children.begin(), place->m_children.end(),
                                     [&]( const MENU_DEF& aChild )
                                     {
                                         return aChild.m_action == drawing;
                                     } );

        BOOST_CHECK_MESSAGE( isListed, drawing->GetName() << " is not an entry of Place" );
    }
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
        "sch.SymbolLibraryControl.showSymbolWizard",           // Symbol Wizard
        "sch.SymbolLibraryControl.deleteSymbol",               // Remove Component
        "sch.SymbolLibraryControl.copySymbolToLibrary",        // Copy Component
        "sch.SymbolLibraryControl.moveSymbolToLibrary",        // Move Component
        "sch.SymbolLibraryControl.newSymbolUnit",              // New Part
        "sch.SymbolLibraryControl.removeSymbolUnit",           // Remove Part
        "(submenu)",                                           // Mode
        "sch.SymbolLibraryControl.showModelManager",           // Model Manager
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


BOOST_AUTO_TEST_CASE( TheSymbolCheckerIsAltiumsComponentRuleCheckInReports )
{
    MENU_DEF        bar = SymbolMenuBar();
    const MENU_DEF* project = menuNamed( bar, wxS( "Project" ) );
    const MENU_DEF* reports = menuNamed( bar, wxS( "Reports" ) );

    BOOST_REQUIRE( project );
    BOOST_REQUIRE( reports );
    BOOST_CHECK( !project->Contains( SCH_ACTIONS::checkSymbol ) );
    BOOST_CHECK( reports->Contains( SCH_ACTIONS::checkSymbol ) );

    std::vector<wxString> labels = labelsOf( *reports );

    BOOST_CHECK( std::find( labels.begin(), labels.end(), wxS( "Component Rule Check..." ) ) != labels.end() );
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

    // The Design root runs Show Datasheet, the one entry the editor lends its letter to (#952)
    BOOST_CHECK_EQUAL( SymbolSequenceRoots().size(), 12u );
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


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SlotProblems( SymbolMenuBar(), SymbolSequenceRoots(), 3 ),
                                        "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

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

#include <interaction/footprint_menus.h>
#include <hotkey_defaults.h>
#include <key_sequence.h>
#include <tool/action_manager.h>
#include <tool/actions.h>
#include <tool/tool_action.h>
#include <tools/pcb_actions.h>

#include "../common/menu_tree_checks.h"

// The footprint editor's menu tree (Altium-style note, #menus-as-data and #panels-and-toolbars): the menu bar of
// Altium's PcbLib editor, as captured, and the Tools entries KiCad can do. The rows are the keys of the entries,
// carried by hand.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P P", "pcb.PadTool.placePad", true },
        { "P K", "pcb.InteractiveDrawing.ruleArea", true },
        { "P L", "pcb.InteractiveDrawing.line", true },
        { "P S", "pcb.InteractiveDrawing.text", true },
        { "P F", "pcb.InteractiveDrawing.rectangle", true },
        { "P E", "pcb.InteractiveDrawing.rectangle", true },
        { "P R", "pcb.InteractiveDrawing.graphicPolygon", true },
        { "P A A", "pcb.InteractiveDrawing.arcCenter", true },
        { "P A E", "pcb.InteractiveDrawing.arc", true },
        { "P A U", "pcb.InteractiveDrawing.circle", true },
        { "P D L", "pcb.InteractiveDrawing.alignedDimension", true },
        { "P D R", "pcb.InteractiveDrawing.radialDimension", true },
        { "P D E", "pcb.InteractiveDrawing.leader", true },
        { "P D C", "pcb.InteractiveDrawing.centerDimension", true },
        { "P B", "pcb.ModuleEditor.manage3DBodies", true },
        { "E D", "common.Interactive.deleteTool", true },
        { "E O S", "common.Control.gridSetOrigin", true },
        { "E O R", "common.Control.gridResetOrigin", true },
        { "M M", "pcb.InteractiveMove.move", true },
        { "M S", "pcb.InteractiveMove.move", true },
        { "M X", "pcb.InteractiveEdit.moveExact", true },
        { "M I", "pcb.InteractiveEdit.flip", true },
        { "M O", "pcb.InteractiveEdit.rotateCcw", true },
        { "S A", "common.Interactive.selectAll", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "S T", "pcb.InteractiveSelection.ToggleSelection", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "A L", "pcb.AlignAndDistribute.alignLeft", true },
        { "A R", "pcb.AlignAndDistribute.alignRight", true },
        { "A T", "pcb.AlignAndDistribute.alignTop", true },
        { "A B", "pcb.AlignAndDistribute.alignBottom", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V S", "common.Control.fullScreen", true },
        { "V U", "common.Control.toggleUnits", true },
        { "V B", "pcb.Control.flipBoard", true },
        { "C C", "pcb.ModuleEditor.checkFootprint", true },
        { "T N", "pcb.ModuleEditor.newFootprint", true },
        { "T W", "pcb.ModuleEditor.createFootprint", true },
        { "T M", "pcb.ModuleEditor.deleteFootprint", true },
        { "T R", "pcb.ModuleEditor.footprintProperties", true },
        { "T B", "pcb.ModuleEditor.manage3DBodies", true },
        { "T H", "pcb.ModuleEditor.ipcFootprintBatchGenerator", true },
        { "T U", "pcb.ModuleEditor.updatePcbFromCurrentFootprint", true },
        { "T A", "pcb.ModuleEditor.updatePcbFromAllFootprints", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "R M", "common.Interactive.measureTool", true },
        { "F S", "common.Control.save", true },
        { "F P", "common.Control.print", true },
    };

    return rows;
}


/// The labels of a menu's entries without their mnemonic marks, separators left out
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


BOOST_AUTO_TEST_SUITE( FootprintMenuTree )


BOOST_AUTO_TEST_CASE( TheBarIsTheOneAltiumsFootprintEditorHasWithNoDesignAndNoRoute )
{
    MENU_DEF bar = FootprintMenuBar();

    // the frame adds Help, so the tree ends at Window
    std::vector<wxString> menus = labelsOf( bar );
    std::vector<wxString> expected = { wxS( "File" ),  wxS( "Edit" ),  wxS( "View" ),    wxS( "Project" ),
                                       wxS( "Place" ), wxS( "Tools" ), wxS( "Reports" ), wxS( "Window" ) };

    BOOST_CHECK_EQUAL_COLLECTIONS( menus.begin(), menus.end(), expected.begin(), expected.end() );
    BOOST_CHECK( menuNamed( bar, wxS( "Design" ) ) == nullptr );
    BOOST_CHECK( menuNamed( bar, wxS( "Route" ) ) == nullptr );
    BOOST_CHECK( menuNamed( bar, wxS( "Options" ) ) == nullptr );
}


BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_DEF bar = FootprintMenuBar();

    BOOST_CHECK_GE( bar.Actions().size(), 100u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( bar, 100 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = FootprintMenuBar();

    BOOST_CHECK_EQUAL( bar.m_children.size(), 8u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 8 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( TheToolsMenuHasAltiumsEntriesThatKiCadCanDoInTheirOrder )
{
    MENU_DEF        bar = FootprintMenuBar();
    const MENU_DEF* tools = menuNamed( bar, wxS( "Tools" ) );

    BOOST_REQUIRE( tools );

    std::vector<const TOOL_ACTION*> actions;

    for( const MENU_DEF& child : tools->m_children )
    {
        if( child.IsAction() )
            actions.push_back( child.m_action );
    }

    const std::vector<std::string> expected = {
        "pcb.ModuleEditor.newFootprint",               // New Blank Footprint
        "pcb.ModuleEditor.createFootprint",            // Footprint Wizard
        "pcb.ModuleEditor.ipcFootprintWizard",         // IPC Compliant Footprint Wizard
        "pcb.ModuleEditor.ipcFootprintBatchGenerator", // IPC Compliant Footprints Batch Generator (#303)
        "pcb.ModuleEditor.deleteFootprint",            // Remove Footprint
        "pcb.ModuleEditor.footprintProperties",        // Footprint Properties
        "pcb.ModuleEditor.manage3DBodies",             // the 3D body manager of the current footprint
        "pcb.ModuleEditor.updatePcbFromCurrentFootprint",
        "pcb.ModuleEditor.updatePcbFromAllFootprints",
    };

    BOOST_REQUIRE_GE( actions.size(), expected.size() );

    for( size_t ii = 0; ii < expected.size(); ++ii )
        BOOST_CHECK_EQUAL( actions[ii]->GetName(), expected[ii] );
}


BOOST_AUTO_TEST_CASE( TheToolsLabelsAreAltiums )
{
    MENU_DEF              bar = FootprintMenuBar();
    std::vector<wxString> labels = labelsOf( *menuNamed( bar, wxS( "Tools" ) ) );

    for( const wxString& wanted :
         { wxS( "New Blank Footprint" ), wxS( "Footprint Wizard..." ), wxS( "Remove Footprint" ),
           wxS( "Footprint Properties..." ), wxS( "Update PCB With Current Footprint" ),
           wxS( "Update PCB With All Footprints" ) } )
    {
        BOOST_CHECK_MESSAGE( std::find( labels.begin(), labels.end(), wanted ) != labels.end(),
                             "Tools has no entry " << wanted );
    }
}


BOOST_AUTO_TEST_CASE( TheEntriesWithNoKiCadCounterpartAreOnTheListOfOmissionsWithAReason )
{
    MENU_DEF bar = FootprintMenuBar();

    BOOST_CHECK( !FootprintMenuOmissions().empty() );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::DisappearanceProblems( bar, FootprintMenuOmissions(), tableRows() ),
            "a row is lost, or its keys do not select its action" );

    // The IPC wizard (#303, piece 2) and its batch generator are both built, so neither is an omission
    int ipcEntries = 0;

    for( const MENU_OMISSION& omission : FootprintMenuOmissions() )
        ipcEntries += std::string( omission.m_sequence ).find( "IPC" ) != std::string::npos ? 1 : 0;

    BOOST_CHECK_EQUAL( ipcEntries, 0 );
}


BOOST_AUTO_TEST_CASE( EverySequenceRunsItsActionWhenTyped )
{
    MENU_DEF bar = FootprintMenuBar();

    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::SequenceProblems( bar, FootprintSequenceRoots(), tableRows() ),
            "a sequence does not run the action it names" );
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenuAndIsBoundToItsLetterInTheProfileTable )
{
    MENU_DEF bar = FootprintMenuBar();

    BOOST_CHECK_EQUAL( FootprintSequenceRoots().size(), 11u );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::RootProblems( bar, FootprintSequenceRoots(), BuildDefaultHotKeyLayer(), tableRows() ),
            "a root is not registered, opens no menu, or is not bound to its letter" );
}


BOOST_AUTO_TEST_CASE( TheMenusAreTheOnesTheEditorHadBeforeAndNothingIsLost )
{
    MENU_DEF bar = FootprintMenuBar();

    // Every action the footprint editor's old, stock menu bar had is still reachable, or is a stock-only extra
    const std::vector<const TOOL_ACTION*> before = {
        &ACTIONS::newLibrary,
        &ACTIONS::addLibrary,
        &PCB_ACTIONS::newFootprint,
        &PCB_ACTIONS::createFootprint,
        &PCB_ACTIONS::editLibFpInFpEditor,
        &ACTIONS::save,
        &ACTIONS::saveAs,
        &ACTIONS::revert,
        &PCB_ACTIONS::importFootprint,
        &PCB_ACTIONS::placeImportedGraphics,
        &PCB_ACTIONS::exportFootprint,
        &PCB_ACTIONS::exportFootprintAsSVG,
        &ACTIONS::exportForOlderVersion,
        &ACTIONS::exportToAltium,
        &PCB_ACTIONS::compareFpLibraryWithFile,
        &PCB_ACTIONS::footprintProperties,
        &ACTIONS::print,
        &ACTIONS::undo,
        &ACTIONS::redo,
        &ACTIONS::cut,
        &ACTIONS::copy,
        &ACTIONS::paste,
        &ACTIONS::doDelete,
        &ACTIONS::duplicate,
        &ACTIONS::selectAll,
        &ACTIONS::unselectAll,
        &PCB_ACTIONS::editTextAndGraphics,
        &PCB_ACTIONS::mirrorInteractive,
        &PCB_ACTIONS::showLibFootprintFieldsTable,
        &PCB_ACTIONS::padTable,
        &PCB_ACTIONS::extendGraphic,
        &PCB_ACTIONS::trimGraphic,
        &PCB_ACTIONS::enumeratePads,
        &ACTIONS::gridOrigin,
        &ACTIONS::showProperties,
        &ACTIONS::showLibraryTree,
        &PCB_ACTIONS::showLayersManager,
        &PCB_ACTIONS::showLayerTabBar,
        &PCB_ACTIONS::toggleHeadsUp,
        &PCB_ACTIONS::nextFootprintTab,
        &PCB_ACTIONS::prevFootprintTab,
        &PCB_ACTIONS::closeFootprintTab,
        &ACTIONS::showFootprintBrowser,
        &ACTIONS::show3DViewer,
        &ACTIONS::zoomInCenter,
        &ACTIONS::zoomOutCenter,
        &ACTIONS::zoomFitScreen,
        &ACTIONS::zoomTool,
        &ACTIONS::zoomRedraw,
        &ACTIONS::fullScreen,
        &PCB_ACTIONS::padDisplayMode,
        &PCB_ACTIONS::graphicsOutlines,
        &PCB_ACTIONS::textOutlines,
        &ACTIONS::highContrastMode,
        &PCB_ACTIONS::layerAlphaDec,
        &PCB_ACTIONS::layerAlphaInc,
        &PCB_ACTIONS::flipBoard,
        &PCB_ACTIONS::placePad,
        &PCB_ACTIONS::drawRuleArea,
        &PCB_ACTIONS::drawLine,
        &PCB_ACTIONS::drawArc,
        &PCB_ACTIONS::drawRectangle,
        &PCB_ACTIONS::drawCircle,
        &PCB_ACTIONS::drawEllipse,
        &PCB_ACTIONS::drawEllipseArc,
        &PCB_ACTIONS::drawPolygon,
        &PCB_ACTIONS::drawBezier,
        &PCB_ACTIONS::placeReferenceImage,
        &PCB_ACTIONS::placeText,
        &PCB_ACTIONS::drawTextBox,
        &PCB_ACTIONS::drawTable,
        &PCB_ACTIONS::placePoint,
        &PCB_ACTIONS::placeBarcode,
        &PCB_ACTIONS::drawOrthogonalDimension,
        &PCB_ACTIONS::drawAlignedDimension,
        &PCB_ACTIONS::drawCenterDimension,
        &PCB_ACTIONS::drawRadialDimension,
        &PCB_ACTIONS::drawLeader,
        &PCB_ACTIONS::setAnchor,
        &ACTIONS::gridSetOrigin,
        &ACTIONS::gridResetOrigin,
        &ACTIONS::measureTool,
        &PCB_ACTIONS::checkFootprint,
        &PCB_ACTIONS::showFootprintUsers,
        &ACTIONS::showDatasheet,
        &PCB_ACTIONS::loadFpFromBoard,
        &PCB_ACTIONS::saveFpToBoard,
        &PCB_ACTIONS::cleanupGraphics,
        &PCB_ACTIONS::repairFootprint,
        &ACTIONS::configurePaths,
        &ACTIONS::showFootprintLibTable,
        &ACTIONS::openPreferences,
    };

    for( const TOOL_ACTION* action : before )
    {
        BOOST_CHECK_MESSAGE( bar.Contains( *action ), action->GetName() << " is not in the footprint editor's tree" );
    }
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::SlotProblems( FootprintMenuBar(), FootprintSequenceRoots(), 6 ),
            "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

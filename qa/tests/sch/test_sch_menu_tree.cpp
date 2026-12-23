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

#include <interaction/sch_menus.h>
#include <hotkey_defaults.h>
#include <kiface_base.h>
#include <key_sequence.h>

#include "../common/menu_tree_checks.h"

// The schematic editor's menu tree (Altium-style note, #menus-as-data). The rows are those marked "=" in the table at
// altium-style-history.md#schematic-sequences, carried by hand: the names are the registered names the table gives.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P P", "sch.InteractiveDrawing.placeSymbol", true },
        { "P W", "sch.InteractiveDrawingLineWireBus.drawWires", true },
        { "P B", "sch.InteractiveDrawingLineWireBus.drawBuses", true },
        { "P U", "sch.InteractiveDrawing.placeBusWireEntry", true },
        { "P N", "sch.InteractiveDrawing.placeLabel", true },
        { "P O", "sch.InteractiveDrawing.placePowerSymbol", true },
        { "P R", "sch.InteractiveDrawing.placeHierarchicalLabel", true },
        { "P C", "sch.InteractiveDrawing.placeGlobalLabel", true },
        { "P S", "sch.InteractiveDrawing.drawSheet", true },
        { "P E", "sch.InteractiveDrawing.placeSheetPin", true },
        { "P J", "sch.InteractiveDrawing.placeJunction", true },
        { "P V N", "sch.InteractiveDrawing.placeNoConnect", true },
        { "P V M", "sch.InteractiveDrawing.placeClassLabel", true },
        { "P V L", "sch.InteractiveDrawing.drawRuleArea", true },
        { "P T", "sch.InteractiveDrawing.placeSchematicText", true },
        { "P F", "sch.InteractiveDrawing.drawTextBox", true },
        { "P D L", "sch.InteractiveDrawingLineWireBus.drawLines", true },
        { "P D R", "sch.InteractiveDrawing.drawRectangle", true },
        { "P D A", "sch.InteractiveDrawing.drawArc", true },
        { "P D U", "sch.InteractiveDrawing.drawCircle", true },
        { "P D E", "sch.InteractiveDrawing.drawEllipse", true },
        { "P D Y", "sch.InteractiveDrawing.drawPolygon", true },
        { "P D B", "sch.InteractiveDrawing.drawBezier", true },
        { "P D G", "sch.InteractiveDrawing.placeImage", true },
        { "E D", "common.Interactive.deleteTool", true },
        { "E W", "sch.InteractiveEdit.breakWire", true },
        { "E N", "sch.EditorControl.findSimilar", true },
        { "M M", "sch.InteractiveMove.move", true },
        { "M S", "sch.InteractiveMove.move", true },
        { "M D", "sch.InteractiveMove.drag", true },
        { "M R", "sch.InteractiveMove.drag", true },
        { "M E", "sch.InteractiveEdit.rotateCCW", true },
        { "M L", "sch.InteractiveEdit.rotateCW", true },
        { "S A", "common.Interactive.selectAll", true },
        { "S C", "sch.InteractiveSelection.SelectConnection", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "A L", "sch.Align.alignLeft", true },
        { "A R", "sch.Align.alignRight", true },
        { "A T", "sch.Align.alignTop", true },
        { "A B", "sch.Align.alignBottom", true },
        { "A C", "sch.Align.alignCenterX", true },
        { "A V", "sch.Align.alignCenterY", true },
        { "A G", "sch.AlignToGrid", true },
        { "Z W", "common.Control.zoomTool", true },
        { "Z I", "common.Control.zoomIn", true },
        { "Z O", "common.Control.zoomOut", true },
        { "Z E", "common.Control.zoomFitSelection", true },
        { "Z L", "common.Control.undoZoom", true },
        { "Z A", "common.Control.zoomFitObjects", true },
        { "Z S", "common.Control.zoomFitScreen", true },
        { "J C", "common.Interactive.find", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V S", "common.Control.fullScreen", true },
        { "V I", "common.Control.zoomIn", true },
        { "V O", "common.Control.zoomOut", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V G G", "common.Control.gridNext", true },
        { "V G R", "common.Control.gridPrev", true },
        { "V G V", "common.Control.toggleGrid", true },
        { "V G S", "common.Control.editGrids", true },
        { "V U", "common.Control.toggleUnits", true },
        { "C C", "sch.InspectionTool.runERC", true },
        { "C O", "sch.EditorControl.schematicSetup", true },
        { "D U", "common.Control.updatePcbFromSchematic", true },
        { "D B", "common.Control.showSymbolBrowser", true },
        { "D N", "sch.EditorControl.exportNetlist", true },
        { "T A A", "sch.EditorControl.annotate", true },
        { "T A U", "sch.EditorControl.annotateQuietly", true },
        { "T A R", "sch.EditorControl.resetAnnotation", true },
        { "T A D", "sch.EditorControl.resetDuplicateAnnotation", true },
        { "T G", "sch.EditorControl.assignFootprints", true },
        { "T R", "sch.EditorControl.editSymbolFields", true },
        { "T L", "sch.InteractiveEdit.updateSymbols", true },
        { "T C", "sch.EditorControl.crossProbe", true },
        { "T D", "common.Control.crossSelectMode", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "R I", "sch.EditorControl.generateBOM", true },
        { "R M", "common.Interactive.measureTool", true },
        { "O D", "common.Control.pageSettings", true },
        { "O S", "common.Control.pageSettings", true },
        { "O P", "common.SuiteControl.openPreferences", true },
        { "O G", "common.Control.editGrids", true },
        { "F S", "common.Control.save", true },
        { "F P", "common.Control.print", true },
    };

    return rows;
}
} // namespace


BOOST_AUTO_TEST_SUITE( SchMenuTree )

BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_GE( bar.Actions().size(), 150u );
    BOOST_CHECK_GT( bar.Actions().size(), bar.m_children.size() );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( bar, 150 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_GE( bar.m_children.size(), 9u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 9 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( NothingTheNoteMarksAsExistingDisappears )
{
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_GE( tableRows().size(), 20u );
    BOOST_CHECK( !SchMenuOmissions().empty() );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::DisappearanceProblems( bar, SchMenuOmissions(), tableRows() ),
                                        "a row of the note's table is lost, or its keys do not select its action" );
}


BOOST_AUTO_TEST_CASE( EverySequenceTheNoteMarksAsExistingRunsItsActionWhenTyped )
{
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_GE( tableRows().size(), 80u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SequenceProblems( bar, SchSequenceRoots(), tableRows() ),
                                        "a sequence of the table does not run the action it names" );
}


BOOST_AUTO_TEST_CASE( EditAlignIsAlsoReachedByEGAsInAltium )
{
    MENU_DEF bar = SchMenuBar();

    const std::vector<std::pair<char, const char*>> entries = {
        { 'L', "sch.Align.alignLeft" },   { 'R', "sch.Align.alignRight" },   { 'T', "sch.Align.alignTop" },
        { 'B', "sch.Align.alignBottom" }, { 'C', "sch.Align.alignCenterX" }, { 'V', "sch.Align.alignCenterY" },
        { 'G', "sch.AlignToGrid" },
    };

    for( const auto& [letter, actionName] : entries )
    {
        const MENU_DEF* viaEdit = KEY_SEQUENCE::Resolve( bar, { 'E', 'G', wxUniChar( letter ) } );
        const MENU_DEF* viaPopup = KEY_SEQUENCE::Resolve( bar, { 'A', wxUniChar( letter ) } );

        BOOST_REQUIRE_MESSAGE( viaEdit && viaEdit->m_action, "E G " << letter << " runs nothing" );
        BOOST_REQUIRE_MESSAGE( viaPopup && viaPopup->m_action, "A " << letter << " runs nothing" );
        BOOST_CHECK_EQUAL( viaEdit->m_action->GetName(), std::string( actionName ) );
        BOOST_CHECK_EQUAL( viaPopup->m_action->GetName(), std::string( actionName ) );
    }
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenuAndIsBoundToItsLetterInTheProfileTable )
{
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_EQUAL( SchSequenceRoots().size(), 15u );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::RootProblems( bar, SchSequenceRoots(), BuildDefaultHotKeyLayer(), tableRows() ),
            "a root is not registered, opens no menu, or is not bound to its letter" );
}


BOOST_AUTO_TEST_CASE( TheKeyOnlyEntriesAreInTheTreeButNotInTheMenuBar )
{
    MENU_DEF bar = SchMenuBar();

    // The Z popup is a menu of the tree that the bar does not show
    const MENU_DEF* zoom = KEY_SEQUENCE::FindRoot( bar, 'Z' );

    BOOST_REQUIRE( zoom );
    BOOST_CHECK( zoom->m_isKeyOnly );

    int keyOnlyEntries = 0;

    bar.Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                keyOnlyEntries += aNode.m_isKeyOnly ? 1 : 0;
            } );

    BOOST_CHECK_GE( keyOnlyEntries, 4 );
}


BOOST_AUTO_TEST_CASE( SaveAsAndOpenAreSequencesOnlyWhereTheMenuHasThem )
{
    // File > Save As and Open are entries of a stand-alone editor: under the project manager they are not in the menu,
    // and so are not typed (F A and F O). Save and Print are always there.
    MENU_DEF bar = SchMenuBar();

    BOOST_CHECK_EQUAL( KEY_SEQUENCE::Resolve( bar, { 'F', 'A' } ) != nullptr, Kiface().IsSingle() );
    BOOST_CHECK_EQUAL( KEY_SEQUENCE::Resolve( bar, { 'F', 'O' } ) != nullptr, Kiface().IsSingle() );
    BOOST_CHECK( KEY_SEQUENCE::Resolve( bar, { 'F', 'S' } ) != nullptr );
    BOOST_CHECK( KEY_SEQUENCE::Resolve( bar, { 'F', 'P' } ) != nullptr );
}


BOOST_AUTO_TEST_CASE( EverySlotIsOneTheFrameFills )
{
    std::vector<std::string> slots = SchMenuBar().Slots();

    BOOST_REQUIRE_EQUAL( slots.size(), 5u );

    for( const std::string& slot : slots )
    {
        BOOST_CHECK_MESSAGE( slot == SCH_MENU_SLOT::OPEN_RECENT || slot == SCH_MENU_SLOT::EXIT
                                     || slot == SCH_MENU_SLOT::PLUGINS || slot == SCH_MENU_SLOT::LANGUAGES
                                     || slot == SCH_MENU_SLOT::DOCUMENT_TABS,
                             "the frame does not fill the slot " << slot );
    }
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SlotProblems( SchMenuBar(), SchSequenceRoots(), 5 ),
                                        "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

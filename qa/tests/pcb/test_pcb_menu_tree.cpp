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

#include <interaction/pcb_menus.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_planning_mode.h>
#include <hotkey_defaults.h>
#include <kiface_base.h>
#include <key_sequence.h>
#include <hotkeys_basic.h>
#include <tool/tool_event.h>
#include <frame_type.h>
#include <tool/action_manager.h>
#include <tool/tool_action.h>

#include "../common/menu_tree_checks.h"

// The PCB editor's menu tree (Altium-style note, #menus-as-data). The rows are those marked "=" in the table at
// altium-style-history.md#pcb-sequences, carried by hand: the names are the registered names the table gives.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P T", "pcb.InteractiveRouter.SingleTrack", true },
        { "U T", "pcb.InteractiveRouter.SingleTrack", true },
        { "U I", "pcb.InteractiveRouter.DiffPair", true },
        { "U R", "pcb.LengthTuner.TuneSingleTrack", true },
        { "U P", "pcb.LengthTuner.TuneDiffPair", true },
        { "U L", "pcb.InteractiveRouter.OptimizeSelected", true },
        { "U C", "pcb.InteractiveRouter.RetraceSelected", true },
        { "U U A", "pcb.GlobalEdit.globalDeletions", true },
        { "P V", "pcb.InteractiveDrawing.via", true },
        { "P C", "pcb.EditorControl.placeFootprint", true },
        { "P G", "pcb.InteractiveDrawing.zone", true },
        { "P Y", "pcb.InteractiveDrawing.pourCutout", true },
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
        { "P P", "pcb.PadTool.placePad", false },
        { "E D", "common.Interactive.deleteTool", true },
        { "E O S", "common.Control.gridSetOrigin", true },
        { "E O R", "common.Control.gridResetOrigin", true },
        { "E N", "pcb.EditorControl.findSimilar", true },
        { "M M", "pcb.InteractiveMove.move", true },
        { "M S", "pcb.InteractiveMove.move", true },
        { "M D", "pcb.InteractiveRouter.Drag45Degree", true },
        { "M C", "pcb.InteractiveEdit.moveComponent", true },
        { "M B", "pcb.InteractiveRouter.BreakTrack", true },
        { "M X", "pcb.InteractiveEdit.moveExact", true },
        { "M I", "pcb.InteractiveEdit.flip", true },
        { "M O", "pcb.InteractiveEdit.rotateCcw", true },
        { "S A", "common.Interactive.selectAll", true },
        { "S B", "pcb.InteractiveSelection.SelectBoard", true },
        { "S C", "pcb.InteractiveSelection.SelectConnection", true },
        { "S N", "pcb.InteractiveSelection.SelectNet", true },
        { "S P", "pcb.InteractiveSelection.SelectConnectedCopper", true },
        { "S O", "pcb.InteractiveSelection.SelectOutsideArea", true },
        { "S U", "pcb.InteractiveSelection.SelectTouchingRectangle", true },
        { "S L", "pcb.InteractiveSelection.SelectTouchingLine", true },
        { "S Y", "pcb.InteractiveSelection.SelectAllOnLayer", true },
        { "S F", "pcb.InteractiveSelection.SelectFreeObjects", true },
        { "S K", "pcb.InteractiveSelection.SelectAllLocked", true },
        { "S G", "pcb.InteractiveSelection.SelectOffGridPads", true },
        { "S T", "pcb.InteractiveSelection.ToggleSelection", true },
        { "X E", "pcb.InteractiveSelection.DeselectLasso", true },
        { "X I", "pcb.InteractiveSelection.DeselectInsideArea", true },
        { "X O", "pcb.InteractiveSelection.DeselectOutsideArea", true },
        { "X L", "pcb.InteractiveSelection.DeselectTouchingLine", true },
        { "X R", "pcb.InteractiveSelection.DeselectTouchingRectangle", true },
        { "X Y", "pcb.InteractiveSelection.DeselectAllOnLayer", true },
        { "X F", "pcb.InteractiveSelection.DeselectFreeObjects", true },
        { "X T", "pcb.InteractiveSelection.ToggleSelection", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "A L", "pcb.AlignAndDistribute.alignLeft", true },
        { "A R", "pcb.AlignAndDistribute.alignRight", true },
        { "A T", "pcb.AlignAndDistribute.alignTop", true },
        { "A B", "pcb.AlignAndDistribute.alignBottom", true },
        { "A C", "pcb.AlignAndDistribute.alignCenterX", true },
        { "A V", "pcb.AlignAndDistribute.alignCenterY", true },
        { "A D", "pcb.AlignAndDistribute.distributeHorizontallyGaps", true },
        { "A S", "pcb.AlignAndDistribute.distributeVerticallyGaps", true },
        { "J C", "pcb.Jump.component", true },
        { "J N", "pcb.Jump.net", true },
        { "J P", "pcb.Jump.pad", true },
        { "J S", "pcb.Jump.string", true },
        { "J A", "pcb.Jump.absoluteOrigin", true },
        { "J O", "pcb.Jump.currentOrigin", true },
        { "V I", "common.Control.zoomIn", true },
        { "V O", "common.Control.zoomOut", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V S", "common.Control.fullScreen", true },
        { "V B", "pcb.Control.flipBoard", true },
        { "V U", "common.Control.toggleUnits", true },
        { "N S A", "pcb.Control.showRatsnest", true },
        { "N H A", "pcb.Control.showRatsnest", true },
        { "N S N", "pcb.EditorControl.showNet", true },
        { "N H N", "pcb.EditorControl.hideNet", true },
        { "D R", "pcb.DRETool.rulesEditor", true },
        { "D W", "pcb.DRETool.ruleWizard", true },
        { "D K", "pcb.EditorControl.layerStackManager", true },
        { "D C", "pcb.EditorControl.boardSetup", true },
        { "O K", "pcb.EditorControl.layerStackManager", true },
        { "O W", "pcb.DRETool.predefinedSizes", true },
        { "D I", "common.Control.updatePcbFromSchematic", true },
        { "D U", "common.Control.updateSchematicFromPCB", true },
        { "D N", "pcb.Control.showNetInspector", true },
        { "T D", "pcb.DRCTool.runDRC", true },
        { "T M", "pcb.DRCTool.resetErrorMarkers", true },
        { "T G A", "pcb.ZoneFiller.zoneFillAll", true },
        { "T G R", "pcb.ZoneFiller.zoneFill", true },
        { "T G M", "pcb.Control.zonesManager", true },
        { "T G O", "pcb.ZoneFiller.zoneFillModified", true },
        { "T G V", "pcb.ZoneFiller.zoneFillViolating", true },
        { "T G H", "pcb.ZoneFiller.zoneShelve", true },
        { "T G E", "pcb.ZoneFiller.zoneRestore", true },
        { "T E", "pcb.GlobalEdit.editTeardrops", true },
        { "T N", "pcb.ReannotateTool.ShowReannotateDialog", true },
        { "T H", "pcb.InteractiveDrawing.drawViaStitchArea", true },
        { "T C", "pcb.EditorControl.crossProbe", true },
        { "T L", "pcb.GlobalEdit.updateFromPcbLibraries", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "O P", "common.SuiteControl.openPreferences", true },
        { "O T", "pcb.InteractiveRouter.SettingsDialog", true },
        { "R L", "pcb.EditorControl.generateBOM", true },
        { "R N", "pcb.InspectionTool.ShowNetlistStatus", true },
        { "R B", "pcb.InspectionTool.ShowBoardReport", true },
        { "R M", "common.Interactive.measureTool", true },
        { "R P", "pcb.InspectionTool.MeasurePrimitives", true },
        { "R S", "pcb.InspectionTool.MeasureSelectedObjects", true },
        { "R R B", "pcb.InspectionTool.ShowBoardStatistics", true },
        { "C C", "pcb.DRCTool.compileDRC", true },
        { "C O", "pcb.EditorControl.boardSetup", true },
        { "F S", "common.Control.save", true },
        { "F P", "common.Control.print", true },
    };

    return rows;
}
} // namespace


/// The rows the engine can run in the PCB editor: those whose action is not on the list of omissions (the pad is
/// placed in the footprint editor, which has no tree of its own)
std::vector<MENU_TREE_ROW> engineRows()
{
    std::vector<MENU_TREE_ROW> rows;

    for( const MENU_TREE_ROW& row : tableRows() )
    {
        bool isOmitted = std::any_of( PcbMenuOmissions().begin(), PcbMenuOmissions().end(),
                                      [&]( const MENU_OMISSION& aOmission )
                                      {
                                          return aOmission.m_actionName
                                                 && std::string( aOmission.m_actionName ) == row.m_actionName;
                                      } );

        if( !isOmitted )
            rows.push_back( row );
    }

    return rows;
}


BOOST_AUTO_TEST_SUITE( PcbMenuTree )

BOOST_AUTO_TEST_CASE( EveryEntryResolvesToARegisteredAction )
{
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_GE( bar.Actions().size(), 200u );
    BOOST_CHECK_GT( bar.Actions().size(), bar.m_children.size() );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( bar, 200 ),
                                        "a menu entry does not resolve to a registered action" );
}


BOOST_AUTO_TEST_CASE( MnemonicsAreUniqueInEveryMenu )
{
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_GE( bar.m_children.size(), 10u );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 10 ),
                                        "a menu shares a key or lacks one, or a label marks another letter" );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ToStrings( bar.EntriesWithoutKey() ), "an entry has no key" );
}


BOOST_AUTO_TEST_CASE( NothingTheNoteMarksAsExistingDisappears )
{
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_GE( tableRows().size(), 20u );
    BOOST_CHECK( !PcbMenuOmissions().empty() );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::DisappearanceProblems( bar, PcbMenuOmissions(), tableRows() ),
                                        "a row of the note's table is lost, or its keys do not select its action" );
}


BOOST_AUTO_TEST_CASE( EverySequenceTheNoteMarksAsExistingRunsItsActionWhenTyped )
{
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_GE( engineRows().size(), 90u );
    BOOST_CHECK_EQUAL( tableRows().size() - engineRows().size(), 1u ); // the pad
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SequenceProblems( bar, PcbSequenceRoots(), engineRows() ),
                                        "a sequence of the table does not run the action it names" );
}


BOOST_AUTO_TEST_CASE( EditDeselectIsAlsoReachedByEEAsInAltium )
{
    MENU_DEF bar = PcbMenuBar();

    const std::vector<std::pair<char, const char*>> entries = {
        { 'E', "pcb.InteractiveSelection.DeselectLasso" },
        { 'I', "pcb.InteractiveSelection.DeselectInsideArea" },
        { 'O', "pcb.InteractiveSelection.DeselectOutsideArea" },
        { 'L', "pcb.InteractiveSelection.DeselectTouchingLine" },
        { 'R', "pcb.InteractiveSelection.DeselectTouchingRectangle" },
        { 'A', "common.Interactive.unselectAll" },
        { 'Y', "pcb.InteractiveSelection.DeselectAllOnLayer" },
        { 'F', "pcb.InteractiveSelection.DeselectFreeObjects" },
        { 'T', "pcb.InteractiveSelection.ToggleSelection" },
    };

    for( const auto& [letter, actionName] : entries )
    {
        const MENU_DEF* viaEdit = KEY_SEQUENCE::Resolve( bar, { 'E', 'E', wxUniChar( letter ) } );
        const MENU_DEF* viaPopup = KEY_SEQUENCE::Resolve( bar, { 'X', wxUniChar( letter ) } );

        BOOST_REQUIRE_MESSAGE( viaEdit && viaEdit->m_action, "E E " << letter << " runs nothing" );
        BOOST_REQUIRE_MESSAGE( viaPopup && viaPopup->m_action, "X " << letter << " runs nothing" );
        BOOST_CHECK_EQUAL( viaEdit->m_action->GetName(), std::string( actionName ) );
        BOOST_CHECK_EQUAL( viaPopup->m_action->GetName(), std::string( actionName ) );
    }

    // The E E copy is for the keys only: the Edit menu draws one DeSelect submenu
    const MENU_DEF* keys = KEY_SEQUENCE::Resolve( bar, { 'E', 'E' } );
    const MENU_DEF* drawn = KEY_SEQUENCE::Resolve( bar, { 'E', 'X' } );

    BOOST_REQUIRE( keys );
    BOOST_REQUIRE( drawn );
    BOOST_CHECK( keys->m_isKeyOnly );
    BOOST_CHECK( !drawn->m_isKeyOnly );
}


BOOST_AUTO_TEST_CASE( EditSelectCarriesAltiumsLettersForEveryItemKiCadCanDo )
{
    MENU_DEF bar = PcbMenuBar();

    const std::vector<std::pair<char, const char*>> entries = {
        { 'E', "common.Interactive.selectSetLasso" },
        { 'I', "common.Interactive.selectSetRect" },
        { 'O', "pcb.InteractiveSelection.SelectOutsideArea" },
        { 'U', "pcb.InteractiveSelection.SelectTouchingRectangle" },
        { 'L', "pcb.InteractiveSelection.SelectTouchingLine" },
        { 'A', "common.Interactive.selectAll" },
        { 'B', "pcb.InteractiveSelection.SelectBoard" },
        { 'N', "pcb.InteractiveSelection.SelectNet" },
        { 'P', "pcb.InteractiveSelection.SelectConnectedCopper" },
        { 'C', "pcb.InteractiveSelection.SelectConnection" },
        { 'Y', "pcb.InteractiveSelection.SelectAllOnLayer" },
        { 'F', "pcb.InteractiveSelection.SelectFreeObjects" },
        { 'K', "pcb.InteractiveSelection.SelectAllLocked" },
        { 'G', "pcb.InteractiveSelection.SelectOffGridPads" },
        { 'T', "pcb.InteractiveSelection.ToggleSelection" },
    };

    for( const auto& [letter, actionName] : entries )
    {
        const MENU_DEF* item = KEY_SEQUENCE::Resolve( bar, { 'E', 'S', wxUniChar( letter ) } );

        BOOST_REQUIRE_MESSAGE( item && item->m_action, "E S " << letter << " runs nothing" );
        BOOST_CHECK_EQUAL( item->m_action->GetName(), std::string( actionName ) );
        BOOST_CHECK( !item->m_isKeyOnly );
    }
}


BOOST_AUTO_TEST_CASE( EditAlignIsAlsoReachedByEGAsInAltium )
{
    MENU_DEF bar = PcbMenuBar();

    const std::vector<std::pair<char, const char*>> entries = {
        { 'L', "pcb.AlignAndDistribute.alignLeft" },
        { 'R', "pcb.AlignAndDistribute.alignRight" },
        { 'T', "pcb.AlignAndDistribute.alignTop" },
        { 'B', "pcb.AlignAndDistribute.alignBottom" },
        { 'C', "pcb.AlignAndDistribute.alignCenterX" },
        { 'V', "pcb.AlignAndDistribute.alignCenterY" },
        { 'D', "pcb.AlignAndDistribute.distributeHorizontallyGaps" },
        { 'S', "pcb.AlignAndDistribute.distributeVerticallyGaps" },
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

    // The E G copy is for the keys only: the Edit menu draws one Align submenu
    const MENU_DEF* keys = KEY_SEQUENCE::Resolve( bar, { 'E', 'G' } );

    BOOST_REQUIRE( keys );
    BOOST_CHECK( keys->m_isKeyOnly );
}


BOOST_AUTO_TEST_CASE( EditAlignItemsCarryTheKeysOfTheirActions )
{
    MENU_DEF bar = PcbMenuBar();

    // The keys the profile binds (the E G popup draws these same keys), and none for the two centers
    const std::vector<std::pair<const char*, int>> expected = {
        { "pcb.AlignAndDistribute.alignLeft", MD_CTRL + MD_SHIFT + 'L' },
        { "pcb.AlignAndDistribute.alignRight", MD_CTRL + MD_SHIFT + 'R' },
        { "pcb.AlignAndDistribute.alignTop", MD_CTRL + MD_SHIFT + 'T' },
        { "pcb.AlignAndDistribute.alignBottom", MD_CTRL + MD_SHIFT + 'B' },
        { "pcb.AlignAndDistribute.alignCenterX", 0 },
        { "pcb.AlignAndDistribute.alignCenterY", 0 },
        { "pcb.AlignAndDistribute.distributeHorizontallyGaps", MD_CTRL + MD_SHIFT + 'H' },
        { "pcb.AlignAndDistribute.distributeVerticallyGaps", MD_CTRL + MD_SHIFT + 'V' },
    };

    const DEFAULT_HOTKEY_LAYER layer = BuildDefaultHotKeyLayer();
    const std::string          scope = ACTION_MANAGER::EditorScopeOf( FRAME_PCB_EDITOR );

    // Edit > Align (E A) is the submenu the bar draws, and its items are actions, so the menu can write their keys
    const MENU_DEF* align = KEY_SEQUENCE::Resolve( bar, { 'E', 'A' } );

    BOOST_REQUIRE( align );
    BOOST_CHECK( !align->m_isKeyOnly );
    BOOST_REQUIRE_EQUAL( align->m_children.size(), expected.size() );

    for( size_t ii = 0; ii < expected.size(); ++ii )
    {
        const MENU_DEF& item = align->m_children[ii];

        BOOST_REQUIRE_MESSAGE( item.m_action, "Edit > Align entry " << ii << " is not an action" );
        BOOST_CHECK( !item.m_isKeyOnly );
        BOOST_CHECK_EQUAL( item.m_action->GetName(), std::string( expected[ii].first ) );

        // The key the menu shows is the one the action resolves to with the default table
        std::pair<int, int> keys = ACTION_MANAGER::ResolveHotKey( *item.m_action, {}, layer, {}, scope );

        BOOST_CHECK_MESSAGE( keys.first == expected[ii].second, expected[ii].first << " resolves to key " << keys.first
                                                                                   << ", expected "
                                                                                   << expected[ii].second );
    }
}


BOOST_AUTO_TEST_CASE( SelectBoardIsAnActionOfItsOwn )
{
    MENU_DEF        bar = PcbMenuBar();
    const MENU_DEF* board = KEY_SEQUENCE::Resolve( bar, { 'S', 'B' } );

    BOOST_REQUIRE( board && board->m_action );
    BOOST_CHECK_EQUAL( board->m_action->GetName(), std::string( "pcb.InteractiveSelection.SelectBoard" ) );
}


BOOST_AUTO_TEST_CASE( BoardPlanningModeTakesDRForRedefineBoardShapeAndGivesItBack )
{
    // Altium's Design menu in Board Planning Mode: Redefine Board Shape (D R), Edit Board Shape (D D), Move Board Shape
    // (D M); the rules editor has D R otherwise (#292)
    struct MODE_RESET
    {
        ~MODE_RESET() { SetPlanningModeActive( false ); }
    } reset;

    MENU_DEF bar = PcbMenuBar();

    auto actionOf = [&]( const std::string& aSequence ) -> const TOOL_ACTION*
    {
        const MENU_DEF* entry = MENU_TREE_CHECKS::ResolveSequence( bar, aSequence );
        return entry ? entry->KeyAction() : nullptr;
    };

    SetPlanningModeActive( false );
    BOOST_CHECK( actionOf( "D R" ) == &PCB_ACTIONS::rulesEditor );
    BOOST_CHECK( actionOf( "D D" ) == nullptr );
    BOOST_CHECK( actionOf( "D M" ) == nullptr );

    SetPlanningModeActive( true );
    BOOST_CHECK( actionOf( "D R" ) == &PCB_ACTIONS::redefineBoardShape );
    BOOST_CHECK( actionOf( "D D" ) == &PCB_ACTIONS::editBoardShape );
    BOOST_CHECK( actionOf( "D M" ) == &PCB_ACTIONS::moveBoardShape );
    BOOST_CHECK( actionOf( "D S D" ) == &PCB_ACTIONS::boardShapeFromSelection );
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::KeyProblems( bar, 10 ),
                                        "planning mode's Design menu has entries that share a key" );

    SetPlanningModeActive( false );
    BOOST_CHECK( actionOf( "D R" ) == &PCB_ACTIONS::rulesEditor );
}


BOOST_AUTO_TEST_CASE( EveryRootOpensAMenuAndIsBoundToItsLetterInTheProfileTable )
{
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_EQUAL( PcbSequenceRoots().size(), 16u );
    MENU_TREE_CHECKS::ExpectNoProblems(
            MENU_TREE_CHECKS::RootProblems( bar, PcbSequenceRoots(), BuildDefaultHotKeyLayer(), tableRows() ),
            "a root is not registered, opens no menu, or is not bound to its letter" );
}


BOOST_AUTO_TEST_CASE( TheNetsRootOpensTheConnectionsMenuAndTheKeyOnlyEntriesAreNotInTheBar )
{
    MENU_DEF bar = PcbMenuBar();

    // N is the Connections submenu of View, whose Show and Hide are entries for the keys only
    const MENU_DEF* nets = KEY_SEQUENCE::FindRoot( bar, 'N' );

    BOOST_REQUIRE( nets );
    BOOST_CHECK( !nets->m_isKeyOnly );
    BOOST_CHECK( KEY_SEQUENCE::FindChild( *nets, 'S' ) != nullptr );
    BOOST_CHECK( KEY_SEQUENCE::FindChild( *nets, 'S' )->m_isKeyOnly );
    BOOST_CHECK( KEY_SEQUENCE::FindChild( *nets, 'H' )->m_isKeyOnly );

    int keyOnlyEntries = 0;

    bar.Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& )
            {
                keyOnlyEntries += aNode.m_isKeyOnly ? 1 : 0;
            } );

    BOOST_CHECK_GE( keyOnlyEntries, 10 ); // J N and J P are menu entries now, no longer key only
}


BOOST_AUTO_TEST_CASE( SaveAsAndOpenAreSequencesOnlyWhereTheMenuHasThem )
{
    // File > Save As and Open are entries of a stand-alone editor: under the project manager they are not in the menu,
    // and so are not typed (F A and F O). Save and Print are always there.
    MENU_DEF bar = PcbMenuBar();

    BOOST_CHECK_EQUAL( KEY_SEQUENCE::Resolve( bar, { 'F', 'A' } ) != nullptr, Kiface().IsSingle() );
    BOOST_CHECK_EQUAL( KEY_SEQUENCE::Resolve( bar, { 'F', 'O' } ) != nullptr, Kiface().IsSingle() );
    BOOST_CHECK( KEY_SEQUENCE::Resolve( bar, { 'F', 'S' } ) != nullptr );
    BOOST_CHECK( KEY_SEQUENCE::Resolve( bar, { 'F', 'P' } ) != nullptr );
}


BOOST_AUTO_TEST_CASE( EverySlotIsOneTheFrameFills )
{
    std::vector<std::string> slots = PcbMenuBar().Slots();

    BOOST_REQUIRE_EQUAL( slots.size(), 7u );

    for( const std::string& slot : slots )
    {
        BOOST_CHECK_MESSAGE( slot == PCB_MENU_SLOT::OPEN_RECENT || slot == PCB_MENU_SLOT::EXIT
                                     || slot == PCB_MENU_SLOT::EXPORT_NETLIST || slot == PCB_MENU_SLOT::PLUGINS
                                     || slot == PCB_MENU_SLOT::LANGUAGES || slot == PCB_MENU_SLOT::DOCUMENT_TABS
                                     || slot == PCB_MENU_SLOT::LAYER_PRESET_SWITCHER,
                             "the frame does not fill the slot " << slot );
    }
}


BOOST_AUTO_TEST_CASE( EverySlotIsReachedByItsKeys )
{
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SlotProblems( PcbMenuBar(), PcbSequenceRoots(), 7 ),
                                        "a slot's key sequence does not reach it" );
}

BOOST_AUTO_TEST_SUITE_END()

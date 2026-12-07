/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software: you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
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

// The PCB editor's menu tree for the Altium-style profile (Altium-style note, 5.4 and 6.3). The rows are the
// note's table 6.3 rows marked "=", carried by hand: the names are the registered names the table gives.

namespace
{
const std::vector<MENU_TREE_ROW>& tableRows()
{
    static const std::vector<MENU_TREE_ROW> rows = {
        { "P T", "pcbnew.InteractiveRouter.SingleTrack", true },
        { "U T", "pcbnew.InteractiveRouter.SingleTrack", true },
        { "U I", "pcbnew.InteractiveRouter.DiffPair", true },
        { "U R", "pcbnew.LengthTuner.TuneSingleTrack", true },
        { "U P", "pcbnew.LengthTuner.TuneDiffPair", true },
        { "U L", "pcbnew.InteractiveRouter.OptimizeSelected", true },
        { "U U A", "pcbnew.GlobalEdit.globalDeletions", true },
        { "P V", "pcbnew.InteractiveDrawing.via", true },
        { "P C", "pcbnew.EditorControl.placeFootprint", true },
        { "P G", "pcbnew.InteractiveDrawing.zone", true },
        { "P K", "pcbnew.InteractiveDrawing.ruleArea", true },
        { "P L", "pcbnew.InteractiveDrawing.line", true },
        { "P S", "pcbnew.InteractiveDrawing.text", true },
        { "P F", "pcbnew.InteractiveDrawing.rectangle", true },
        { "P E", "pcbnew.InteractiveDrawing.rectangle", true },
        { "P R", "pcbnew.InteractiveDrawing.graphicPolygon", true },
        { "P A A", "pcbnew.InteractiveDrawing.arcCenter", true },
        { "P A E", "pcbnew.InteractiveDrawing.arc", true },
        { "P A U", "pcbnew.InteractiveDrawing.circle", true },
        { "P D L", "pcbnew.InteractiveDrawing.alignedDimension", true },
        { "P D R", "pcbnew.InteractiveDrawing.radialDimension", true },
        { "P D E", "pcbnew.InteractiveDrawing.leader", true },
        { "P D C", "pcbnew.InteractiveDrawing.centerDimension", true },
        { "P P", "pcbnew.PadTool.placePad", false },
        { "E D", "common.Interactive.deleteTool", true },
        { "E O S", "common.Control.gridSetOrigin", true },
        { "E O R", "common.Control.gridResetOrigin", true },
        { "E N", "pcbnew.EditorControl.findSimilar", true },
        { "M M", "pcbnew.InteractiveMove.move", true },
        { "M S", "pcbnew.InteractiveMove.move", true },
        { "M D", "pcbnew.InteractiveRouter.Drag45Degree", true },
        { "M C", "pcbnew.InteractiveEdit.moveComponent", true },
        { "M B", "pcbnew.InteractiveRouter.BreakTrack", true },
        { "M X", "pcbnew.InteractiveEdit.moveExact", true },
        { "M I", "pcbnew.InteractiveEdit.flip", true },
        { "M O", "pcbnew.InteractiveEdit.rotateCcw", true },
        { "S A", "common.Interactive.selectAll", true },
        { "S B", "pcbnew.InteractiveSelection.SelectBoard", true },
        { "S C", "pcbnew.InteractiveSelection.SelectConnection", true },
        { "S N", "pcbnew.InteractiveSelection.SelectNet", true },
        { "S P", "pcbnew.InteractiveSelection.SelectConnectedCopper", true },
        { "S O", "pcbnew.InteractiveSelection.SelectOutsideArea", true },
        { "S U", "pcbnew.InteractiveSelection.SelectTouchingRectangle", true },
        { "S L", "pcbnew.InteractiveSelection.SelectTouchingLine", true },
        { "S Y", "pcbnew.InteractiveSelection.SelectAllOnLayer", true },
        { "S F", "pcbnew.InteractiveSelection.SelectFreeObjects", true },
        { "S K", "pcbnew.InteractiveSelection.SelectAllLocked", true },
        { "S G", "pcbnew.InteractiveSelection.SelectOffGridPads", true },
        { "S T", "pcbnew.InteractiveSelection.ToggleSelection", true },
        { "X E", "pcbnew.InteractiveSelection.DeselectLasso", true },
        { "X I", "pcbnew.InteractiveSelection.DeselectInsideArea", true },
        { "X O", "pcbnew.InteractiveSelection.DeselectOutsideArea", true },
        { "X L", "pcbnew.InteractiveSelection.DeselectTouchingLine", true },
        { "X R", "pcbnew.InteractiveSelection.DeselectTouchingRectangle", true },
        { "X Y", "pcbnew.InteractiveSelection.DeselectAllOnLayer", true },
        { "X F", "pcbnew.InteractiveSelection.DeselectFreeObjects", true },
        { "X T", "pcbnew.InteractiveSelection.ToggleSelection", true },
        { "S I", "common.Interactive.selectSetRect", true },
        { "S E", "common.Interactive.selectSetLasso", true },
        { "X A", "common.Interactive.unselectAll", true },
        { "A L", "pcbnew.AlignAndDistribute.alignLeft", true },
        { "A R", "pcbnew.AlignAndDistribute.alignRight", true },
        { "A T", "pcbnew.AlignAndDistribute.alignTop", true },
        { "A B", "pcbnew.AlignAndDistribute.alignBottom", true },
        { "A C", "pcbnew.AlignAndDistribute.alignCenterX", true },
        { "A V", "pcbnew.AlignAndDistribute.alignCenterY", true },
        { "A D", "pcbnew.AlignAndDistribute.distributeHorizontallyGaps", true },
        { "A S", "pcbnew.AlignAndDistribute.distributeVerticallyGaps", true },
        { "J C", "pcbnew.Jump.component", true },
        { "J N", "pcbnew.Jump.net", true },
        { "J P", "pcbnew.Jump.pad", true },
        { "J A", "pcbnew.Jump.absoluteOrigin", true },
        { "J O", "pcbnew.Jump.currentOrigin", true },
        { "V I", "common.Control.zoomIn", true },
        { "V O", "common.Control.zoomOut", true },
        { "V F", "common.Control.zoomFitObjects", true },
        { "V D", "common.Control.zoomFitScreen", true },
        { "V A", "common.Control.zoomTool", true },
        { "V E", "common.Control.zoomFitSelection", true },
        { "V Z", "common.Control.undoZoom", true },
        { "V S", "common.Control.fullScreen", true },
        { "V B", "pcbnew.Control.flipBoard", true },
        { "V U", "common.Control.toggleUnits", true },
        { "N S A", "pcbnew.Control.showRatsnest", true },
        { "N H A", "pcbnew.Control.showRatsnest", true },
        { "N S N", "pcbnew.EditorControl.showNet", true },
        { "N H N", "pcbnew.EditorControl.hideNet", true },
        { "D R", "pcbnew.DRETool.rulesEditor", true },
        { "D W", "pcbnew.DRETool.ruleWizard", true },
        { "D K", "pcbnew.EditorControl.layerStackManager", true },
        { "D C", "pcbnew.EditorControl.boardSetup", true },
        { "O K", "pcbnew.EditorControl.layerStackManager", true },
        { "O W", "pcbnew.DRETool.predefinedSizes", true },
        { "D I", "common.Control.updatePcbFromSchematic", true },
        { "D U", "common.Control.updateSchematicFromPCB", true },
        { "D N", "pcbnew.Control.showNetInspector", true },
        { "T D", "pcbnew.DRCTool.runDRC", true },
        { "T M", "pcbnew.DRCTool.resetErrorMarkers", true },
        { "T G A", "pcbnew.ZoneFiller.zoneFillAll", true },
        { "T G R", "pcbnew.ZoneFiller.zoneFill", true },
        { "T G M", "pcbnew.Control.zonesManager", true },
        { "T G O", "pcbnew.ZoneFiller.zoneFillModified", true },
        { "T G H", "pcbnew.ZoneFiller.zoneShelve", true },
        { "T G E", "pcbnew.ZoneFiller.zoneRestore", true },
        { "T E", "pcbnew.GlobalEdit.editTeardrops", true },
        { "T N", "pcbnew.ReannotateTool.ShowReannotateDialog", true },
        { "T H", "pcbnew.InteractiveDrawing.drawViaStitchArea", true },
        { "T C", "pcbnew.EditorControl.crossProbe", true },
        { "T P", "common.SuiteControl.openPreferences", true },
        { "O P", "common.SuiteControl.openPreferences", true },
        { "O T", "pcbnew.InteractiveRouter.SettingsDialog", true },
        { "R L", "pcbnew.EditorControl.generateBOM", true },
        { "R N", "pcbnew.InspectionTool.ShowNetlistStatus", true },
        { "R B", "pcbnew.InspectionTool.ShowBoardReport", true },
        { "R M", "common.Interactive.measureTool", true },
        { "R P", "pcbnew.InspectionTool.MeasurePrimitives", true },
        { "R S", "pcbnew.InspectionTool.MeasureSelectedObjects", true },
        { "R R B", "pcbnew.InspectionTool.ShowBoardStatistics", true },
        { "C C", "pcbnew.DRCTool.compileDRC", true },
        { "C O", "pcbnew.EditorControl.boardSetup", true },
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
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::MnemonicProblems( bar, 10 ),
                                        "a menu has entries that share a mnemonic, or a menu has none" );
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
                                        "a sequence of the note's table 6.3 does not run the action the note names" );
}


BOOST_AUTO_TEST_CASE( EditDeselectIsAlsoReachedByEEAsInAltium )
{
    MENU_DEF bar = PcbMenuBar();

    const std::vector<std::pair<char, const char*>> entries = {
        { 'E', "pcbnew.InteractiveSelection.DeselectLasso" },
        { 'I', "pcbnew.InteractiveSelection.DeselectInsideArea" },
        { 'O', "pcbnew.InteractiveSelection.DeselectOutsideArea" },
        { 'L', "pcbnew.InteractiveSelection.DeselectTouchingLine" },
        { 'R', "pcbnew.InteractiveSelection.DeselectTouchingRectangle" },
        { 'A', "common.Interactive.unselectAll" },
        { 'Y', "pcbnew.InteractiveSelection.DeselectAllOnLayer" },
        { 'F', "pcbnew.InteractiveSelection.DeselectFreeObjects" },
        { 'T', "pcbnew.InteractiveSelection.ToggleSelection" },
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
        { 'O', "pcbnew.InteractiveSelection.SelectOutsideArea" },
        { 'U', "pcbnew.InteractiveSelection.SelectTouchingRectangle" },
        { 'L', "pcbnew.InteractiveSelection.SelectTouchingLine" },
        { 'A', "common.Interactive.selectAll" },
        { 'B', "pcbnew.InteractiveSelection.SelectBoard" },
        { 'N', "pcbnew.InteractiveSelection.SelectNet" },
        { 'P', "pcbnew.InteractiveSelection.SelectConnectedCopper" },
        { 'C', "pcbnew.InteractiveSelection.SelectConnection" },
        { 'Y', "pcbnew.InteractiveSelection.SelectAllOnLayer" },
        { 'F', "pcbnew.InteractiveSelection.SelectFreeObjects" },
        { 'K', "pcbnew.InteractiveSelection.SelectAllLocked" },
        { 'G', "pcbnew.InteractiveSelection.SelectOffGridPads" },
        { 'T', "pcbnew.InteractiveSelection.ToggleSelection" },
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
        { 'L', "pcbnew.AlignAndDistribute.alignLeft" },
        { 'R', "pcbnew.AlignAndDistribute.alignRight" },
        { 'T', "pcbnew.AlignAndDistribute.alignTop" },
        { 'B', "pcbnew.AlignAndDistribute.alignBottom" },
        { 'C', "pcbnew.AlignAndDistribute.alignCenterX" },
        { 'V', "pcbnew.AlignAndDistribute.alignCenterY" },
        { 'D', "pcbnew.AlignAndDistribute.distributeHorizontallyGaps" },
        { 'S', "pcbnew.AlignAndDistribute.distributeVerticallyGaps" },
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
        { "pcbnew.AlignAndDistribute.alignLeft", MD_CTRL + MD_SHIFT + 'L' },
        { "pcbnew.AlignAndDistribute.alignRight", MD_CTRL + MD_SHIFT + 'R' },
        { "pcbnew.AlignAndDistribute.alignTop", MD_CTRL + MD_SHIFT + 'T' },
        { "pcbnew.AlignAndDistribute.alignBottom", MD_CTRL + MD_SHIFT + 'B' },
        { "pcbnew.AlignAndDistribute.alignCenterX", 0 },
        { "pcbnew.AlignAndDistribute.alignCenterY", 0 },
        { "pcbnew.AlignAndDistribute.distributeHorizontallyGaps", MD_CTRL + MD_SHIFT + 'H' },
        { "pcbnew.AlignAndDistribute.distributeVerticallyGaps", MD_CTRL + MD_SHIFT + 'V' },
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
    BOOST_CHECK_EQUAL( board->m_action->GetName(), std::string( "pcbnew.InteractiveSelection.SelectBoard" ) );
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
    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::MnemonicProblems( bar, 10 ),
                                        "planning mode's Design menu has entries that share a mnemonic" );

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

BOOST_AUTO_TEST_SUITE_END()

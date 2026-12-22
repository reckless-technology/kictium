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

#include <key_sequence.h>
#include <menu_def.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/conditional_menu.h>
#include <tool/selection.h>

#include "menu_tree_checks.h"

#include <memory>
#include <string>
#include <vector>

// MENU_DEF, its walkers and the builders that turn a tree into menus (Altium-style note, #menus-as-data), on small
// synthetic trees. The editors' real trees are checked in qa_sch and qa_pcb, where their actions are linked.

namespace
{
/// An action that registers nothing and has no name: the default constructor is protected for this reason.
class UNREGISTERED_ACTION : public TOOL_ACTION
{
public:
    UNREGISTERED_ACTION() :
            TOOL_ACTION()
    {
    }
};

/// A tree that uses each kind of node once: a menu with an entry, a separator, a submenu and a slot.
MENU_DEF syntheticBar()
{
    using M = MENU_DEF;

    return M::Submenu( wxEmptyString,
                       { M::Submenu( 'E', wxS( "&Edit" ),
                                     { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                                       M::Item( 'R', wxS( "&Redo" ), ACTIONS::redo ), M::Separator(),
                                       M::Submenu( 'M', wxS( "&More" ),
                                                   { M::Item( 'T', wxS( "Cu&t" ), ACTIONS::cut ),
                                                     M::CheckItem( 'C', wxS( "&Copy" ), ACTIONS::copy ) } ),
                                       M::Slot( 'L', wxS( "&Language" ), "languages" ) } ),
                         M::Submenu( 'V', wxS( "&View" ), { M::Item( 'I', wxS( "Zoom &In" ), ACTIONS::zoomIn ) } ) } );
}
} // namespace


BOOST_AUTO_TEST_SUITE( MenuDef )

BOOST_AUTO_TEST_CASE( MnemonicIsTheLetterAfterTheFirstSingleAmpersand )
{
    BOOST_CHECK( MENU_DEF::Item( wxS( "&Undo" ), ACTIONS::undo ).Mnemonic() == 'U' );
    BOOST_CHECK( MENU_DEF::Item( wxS( "Cu&t" ), ACTIONS::cut ).Mnemonic() == 'T' );
    BOOST_CHECK( MENU_DEF::Item( wxS( "&t" ), ACTIONS::cut ).Mnemonic() == 'T' ); // case does not matter
    BOOST_CHECK( MENU_DEF::Item( wxS( "Save && Close" ), ACTIONS::save ).Mnemonic() == 0 );
    BOOST_CHECK( MENU_DEF::Item( wxS( "Save && &Close" ), ACTIONS::save ).Mnemonic() == 'C' );
    BOOST_CHECK( MENU_DEF::Item( wxS( "Copy" ), ACTIONS::copy ).Mnemonic() == 0 );
    BOOST_CHECK( MENU_DEF::Item( wxS( "Trailing &" ), ACTIONS::copy ).Mnemonic() == 0 );
    BOOST_CHECK( MENU_DEF::Separator().Mnemonic() == 0 );
}


BOOST_AUTO_TEST_CASE( WalkVisitsEveryNodeParentsFirst )
{
    MENU_DEF bar = syntheticBar();

    std::vector<wxString> labels;
    std::vector<wxString> paths;

    bar.Walk(
            [&]( const MENU_DEF& aNode, const std::vector<wxString>& aPath )
            {
                labels.push_back( aNode.IsSeparator() ? wxString( wxS( "-" ) ) : aNode.m_label );
                paths.push_back( aPath.empty() ? wxString( wxS( "." ) ) : aPath.back() );
            } );

    BOOST_REQUIRE_EQUAL( labels.size(), 10u );
    BOOST_CHECK_EQUAL( labels[0], wxS( "&Edit" ) );
    BOOST_CHECK_EQUAL( labels[1], wxS( "&Undo" ) );
    BOOST_CHECK_EQUAL( labels[4], wxS( "&More" ) );
    BOOST_CHECK_EQUAL( labels[5], wxS( "Cu&t" ) );
    BOOST_CHECK_EQUAL( paths[5], wxS( "&More" ) );
    BOOST_CHECK_EQUAL( paths[0], wxS( "." ) );

    BOOST_CHECK_EQUAL( bar.Actions().size(), 5u );
    BOOST_CHECK( bar.Contains( ACTIONS::cut ) );
    BOOST_CHECK( !bar.Contains( ACTIONS::paste ) );
    BOOST_REQUIRE_EQUAL( bar.Slots().size(), 1u );
    BOOST_CHECK_EQUAL( bar.Slots()[0], "languages" );
}


BOOST_AUTO_TEST_CASE( ASyntheticTreeIsClean )
{
    MENU_DEF bar = syntheticBar();

    BOOST_CHECK( bar.DuplicateKeys().empty() );
    BOOST_CHECK( bar.UnresolvedActions( ACTION_MANAGER::GetActionList() ).empty() );
}


BOOST_AUTO_TEST_CASE( AnEntryThatIsNotThereTakesNoKeyFromOneThatIs )
{
    using M = MENU_DEF;

    // Rules and Redefine share R, as in Board Planning Mode: one is built at a time, so they do not clash
    bool isPlanning = false;

    MENU_DEF bar = M::Submenu( wxEmptyString, { M::Submenu( 'D', wxS( "&Design" ),
                                                            { M::Item( 'R', wxS( "&Redefine" ), ACTIONS::undo )
                                                                      .When(
                                                                              [&]()
                                                                              {
                                                                                  return isPlanning;
                                                                              } ),
                                                              M::Item( 'R', wxS( "&Rules" ), ACTIONS::redo )
                                                                      .When(
                                                                              [&]()
                                                                              {
                                                                                  return !isPlanning;
                                                                              } ) } ) } );

    BOOST_CHECK( bar.DuplicateKeys().empty() );
    isPlanning = true;
    BOOST_CHECK( bar.DuplicateKeys().empty() );

    // Both there: a clash
    MENU_DEF both = M::Submenu( wxEmptyString, { M::Submenu( 'D', wxS( "&Design" ),
                                                             { M::Item( 'R', wxS( "&Redefine" ), ACTIONS::undo )
                                                                       .When(
                                                                               [&]()
                                                                               {
                                                                                   return true;
                                                                               } ),
                                                               M::Item( 'R', wxS( "&Rules" ), ACTIONS::redo ) } ) } );

    BOOST_CHECK_EQUAL( both.DuplicateKeys().size(), 1u );
}


BOOST_AUTO_TEST_CASE( ADuplicateKeyIsFoundAtEveryLevel )
{
    using M = MENU_DEF;

    // The two entries of the submenu share U, and the two menus of the bar share E
    MENU_DEF bar = M::Submenu(
            wxEmptyString, { M::Submenu( 'E', wxS( "&Edit" ),
                                         { M::Submenu( 'S', wxS( "&Sub" ),
                                                       { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                                                         M::Item( 'U', wxS( "Red&u" ), ACTIONS::redo ) } ) } ),
                             M::Submenu( 'E', wxS( "&Extra" ), { M::Item( 'C', wxS( "&Cut" ), ACTIONS::cut ) } ) } );

    std::vector<wxString> messages = bar.DuplicateKeys();

    BOOST_REQUIRE_EQUAL( messages.size(), 2u );

    bool isTopLevelFound = false;
    bool isSubmenuFound = false;

    for( const wxString& message : messages )
    {
        isTopLevelFound |= message.Contains( wxS( "(top level)" ) ) && message.Contains( wxS( "&Extra" ) );
        isSubmenuFound |= message.Contains( wxS( "&Edit > &Sub" ) ) && message.Contains( wxS( "Red&u" ) );
    }

    BOOST_CHECK( isTopLevelFound );
    BOOST_CHECK( isSubmenuFound );
}


BOOST_AUTO_TEST_CASE( AnActionThatIsNotRegisteredIsNamedOrDescribed )
{
    using M = MENU_DEF;

    UNREGISTERED_ACTION unregistered;

    MENU_DEF bar = M::Submenu( wxEmptyString, { M::Submenu( 'E', wxS( "&Edit" ),
                                                            { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                                                              M::Item( 'G', wxS( "&Ghost" ), unregistered ),
                                                              M::Submenu( 'E', wxS( "&Empty" ), {} ) } ) } );

    std::vector<wxString> messages = bar.UnresolvedActions( ACTION_MANAGER::GetActionList() );

    BOOST_REQUIRE_EQUAL( messages.size(), 2u );
    BOOST_CHECK( messages[0].Contains( wxS( "&Ghost" ) ) );
    BOOST_CHECK( messages[1].Contains( wxS( "&Empty" ) ) );

    // A named action that is missing from the list of registered ones is named in the message
    std::list<TOOL_ACTION*> withoutUndo;

    for( TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
    {
        if( action != &ACTIONS::undo )
            withoutUndo.push_back( action );
    }

    messages = bar.UnresolvedActions( withoutUndo );

    BOOST_REQUIRE_EQUAL( messages.size(), 3u );
    BOOST_CHECK( messages[0].Contains( wxString( ACTIONS::undo.GetName() ) ) );
}


BOOST_AUTO_TEST_CASE( AnEmptyOrFaultyTreeFailsTheEditorChecks )
{
    MENU_DEF empty = MENU_DEF::Submenu( wxEmptyString, {} );

    BOOST_CHECK( empty.Actions().empty() );
    BOOST_CHECK( empty.Slots().empty() );
    BOOST_CHECK( !MENU_TREE_CHECKS::ActionProblems( empty, 1 ).empty() );
    BOOST_CHECK( !MENU_TREE_CHECKS::KeyProblems( empty, 1 ).empty() );
    BOOST_CHECK( !MENU_TREE_CHECKS::DisappearanceProblems( empty, {}, {} ).empty() );

    // The same checks pass on a clean tree that is large enough
    MENU_DEF bar = syntheticBar();

    BOOST_CHECK( MENU_TREE_CHECKS::ActionProblems( bar, 5 ).empty() );
    BOOST_CHECK( MENU_TREE_CHECKS::KeyProblems( bar, 2 ).empty() );
    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::ActionProblems( bar, 6 ).size(), 1u ); // one more than it has

    // A row whose action is nowhere in the tree and not omitted is a problem, and an omission makes it none
    std::vector<MENU_OMISSION> omitted = { { "E P", nullptr, "reason" } };
    std::vector<MENU_TREE_ROW> rows = { { "E P", "common.Interactive.selectAll", false } };

    BOOST_REQUIRE( MENU_TREE_CHECKS::FindRegistered( "common.Interactive.selectAll" ) );
    BOOST_CHECK( !bar.Contains( *MENU_TREE_CHECKS::FindRegistered( "common.Interactive.selectAll" ) ) );
    BOOST_CHECK( !MENU_TREE_CHECKS::DisappearanceProblems( bar, omitted, rows ).empty() ); // fewer than 20 rows

    std::vector<MENU_TREE_ROW> manyRows( 20, rows[0] );
    std::vector<MENU_TREE_ROW> keptRows( 20, MENU_TREE_ROW{ "E U", "common.Interactive.undo", true } );
    std::vector<MENU_TREE_ROW> wrongKeys( 20, MENU_TREE_ROW{ "E R", "common.Interactive.undo", true } );

    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::DisappearanceProblems( bar, omitted, manyRows ).size(), 20u );
    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::DisappearanceProblems(
                               bar, { { "E P", "common.Interactive.selectAll", "reason" } }, manyRows )
                               .size(),
                       0u );

    // Rows whose action is in the tree pass, and keys that select another entry are a problem
    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::DisappearanceProblems( bar, omitted, keptRows ).size(), 0u );
    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::DisappearanceProblems( bar, omitted, wrongKeys ).size(), 20u );
}


BOOST_AUTO_TEST_CASE( TheActionMenuHasTheTreesLabelsSeparatorsAndSubmenus )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    MENU_DEF bar = syntheticBar();

    std::unique_ptr<ACTION_MENU> menu(
            BuildActionMenu( bar.m_children[0], nullptr,
                             []( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
                             {
                                 BOOST_CHECK_EQUAL( aSlot, "languages" );
                                 aParent.Append( wxID_ANY, aNode.m_label );
                                 return true;
                             } ) );

    BOOST_CHECK_EQUAL( menu->GetTitle(), wxS( "&Edit" ) );

    wxMenuItemList& items = menu->GetMenuItems();
    BOOST_REQUIRE_EQUAL( items.GetCount(), 5u );

    auto itemAt = [&]( size_t aIndex )
    {
        return items.Item( aIndex )->GetData();
    };

    BOOST_CHECK_EQUAL( itemAt( 0 )->GetItemLabel(), wxS( "&Undo" ) );
    BOOST_CHECK_EQUAL( itemAt( 0 )->GetId(), ACTIONS::undo.GetUIId() );
    BOOST_CHECK_EQUAL( itemAt( 1 )->GetItemLabel(), wxS( "&Redo" ) );
    BOOST_CHECK( itemAt( 2 )->IsSeparator() );

    BOOST_REQUIRE( itemAt( 3 )->IsSubMenu() );
    wxMenu* submenu = itemAt( 3 )->GetSubMenu();
    BOOST_CHECK_EQUAL( itemAt( 3 )->GetItemLabel(), wxS( "&More" ) );
    BOOST_REQUIRE_EQUAL( submenu->GetMenuItemCount(), 2u );
    BOOST_CHECK_EQUAL( submenu->FindItemByPosition( 0 )->GetItemLabel(), wxS( "Cu&t" ) );
    BOOST_CHECK_EQUAL( submenu->FindItemByPosition( 0 )->GetKind(), wxITEM_NORMAL );
    BOOST_CHECK_EQUAL( submenu->FindItemByPosition( 1 )->GetKind(), wxITEM_CHECK );

    // The slot's filler put its entry where the slot stands
    BOOST_CHECK_EQUAL( itemAt( 4 )->GetItemLabel(), wxS( "&Language" ) );
}


// A slot that no filler fills leaves its place empty, which no one would notice in a menu bar: a new slot name the
// frame does not know yet, or a typo. Building the menu reports it (#838). wxWidgets keeps its assertions in release
// builds unless wxDEBUG_LEVEL is set to 0, so this fires in every build Kictium makes; the case says so if not.
BOOST_AUTO_TEST_CASE( ASlotNoFillerFillsIsReported )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    using M = MENU_DEF;

    ACTION_MANAGER actionManager( nullptr );

    const MENU_DEF menu =
            M::Submenu( 'F', wxS( "&File" ),
                        { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ), M::Slot( 'K', wxS( "&Known" ), "known" ),
                          M::Slot( 'U', wxS( "&Unknown" ), "unknown" ) } );

    std::vector<std::string> asked;

    MENU_SLOT_FILLER fillKnown = [&]( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
    {
        asked.push_back( aSlot );

        if( aSlot != "known" )
            return false;

        aParent.Append( wxID_ANY, aNode.m_label );
        return true;
    };

    // Every slot is filled: no report
    const MENU_DEF known = M::Submenu( 'F', wxS( "&File" ), { M::Slot( 'K', wxS( "&Known" ), "known" ) } );
    std::unique_ptr<ACTION_MENU> filled( BuildActionMenu( known, nullptr, fillKnown ) );
    BOOST_CHECK_EQUAL( filled->GetMenuItemCount(), 1u );

    asked.clear();

#if wxDEBUG_LEVEL > 0
    CHECK_WX_ASSERT( delete BuildActionMenu( menu, nullptr, fillKnown ) );

    // No filler at all, on a tree that has slots, is the same mistake
    CHECK_WX_ASSERT( delete BuildActionMenu( menu, nullptr ) );
#else
    BOOST_TEST_MESSAGE( "wx assertions are off in this build: an unfilled slot is only left empty" );
    std::unique_ptr<ACTION_MENU> partial( BuildActionMenu( menu, nullptr, fillKnown ) );
    BOOST_CHECK_EQUAL( partial->GetMenuItemCount(), 2u );
#endif

    // The filler was asked for both slots, in the tree's order
    BOOST_REQUIRE_GE( asked.size(), 2u );
    BOOST_CHECK_EQUAL( asked[0], "known" );
    BOOST_CHECK_EQUAL( asked[1], "unknown" );
}


BOOST_AUTO_TEST_CASE( TheCommonSlotNamesAreThePlainNames )
{
    // The four editors' trees name these slots, through their own aliases; FillCommonMenuSlot() fills them
    BOOST_CHECK_EQUAL( std::string( COMMON_MENU_SLOT::PLUGINS ), "plugins" );
    BOOST_CHECK_EQUAL( std::string( COMMON_MENU_SLOT::LANGUAGES ), "languages" );
}


BOOST_AUTO_TEST_CASE( AnEntryThatIsNotAvailableIsLeftOut )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    using M = MENU_DEF;

    bool isOn = false;

    MENU_DEF menu =
            M::Submenu( 'T', wxS( "&Test" ),
                        { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ), M::Item( 'R', wxS( "&Redo" ), ACTIONS::redo )
                                                                                 .When(
                                                                                         [&]()
                                                                                         {
                                                                                             return isOn;
                                                                                         } ) } );

    std::unique_ptr<ACTION_MENU> off( BuildActionMenu( menu, nullptr ) );
    BOOST_CHECK_EQUAL( off->GetMenuItemCount(), 1u );

    isOn = true;

    std::unique_ptr<ACTION_MENU> on( BuildActionMenu( menu, nullptr ) );
    BOOST_CHECK_EQUAL( on->GetMenuItemCount(), 2u );

    // The tree still has the entry: the key-sequence engine and the tests see it either way
    BOOST_CHECK( menu.Contains( ACTIONS::redo ) );
}


BOOST_AUTO_TEST_CASE( AKeyOnlyEntryIsInTheTreeAndInNoMenu )
{
    using M = MENU_DEF;

    // The tree: what the engine and the tests read
    MENU_DEF bar = M::Submenu(
            wxEmptyString,
            { M::Submenu(
                      'T', wxS( "&Test" ),
                      { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                        M::Item( 'R', wxS( "&Redo" ), ACTIONS::redo ).KeyOnly(),
                        M::Submenu( 'H', wxS( "&Hidden" ), { M::Item( 'C', wxS( "&Cut" ), ACTIONS::cut ) } ).KeyOnly(),
                        M::Item( 'I', wxS( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ) } ),
              M::Submenu( 'P', wxS( "&Popup" ), { M::Item( 'F', wxS( "&Find" ), ACTIONS::find ) } ).KeyOnly() } );

    BOOST_CHECK( bar.Contains( ACTIONS::redo ) );
    BOOST_CHECK( bar.Contains( ACTIONS::cut ) );
    BOOST_CHECK( bar.Contains( ACTIONS::find ) );

    // A key action is in the tree beside the menu's own, and one that is not in it is not
    BOOST_CHECK( bar.Contains( ACTIONS::zoomInCenter ) );
    BOOST_CHECK( bar.Contains( ACTIONS::zoomIn ) );
    BOOST_CHECK( !bar.Contains( ACTIONS::zoomOut ) );

    BOOST_CHECK( bar.m_children[0].m_children[3].KeyAction() == &ACTIONS::zoomIn );
    BOOST_CHECK( bar.m_children[0].m_children[0].KeyAction() == &ACTIONS::undo );
    BOOST_CHECK( !bar.m_children[0].m_children[0].m_isKeyOnly );
    BOOST_CHECK( bar.m_children[0].m_children[1].m_isKeyOnly );

    // The mnemonic of a key-only entry counts for duplicates, so the engine never has two ways to a letter
    MENU_DEF twin =
            M::Submenu( wxEmptyString, { M::Submenu( 'T', wxS( "&Test" ),
                                                     { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                                                       M::Item( 'U', wxS( "&Under" ), ACTIONS::redo ).KeyOnly() } ) } );
    BOOST_CHECK_EQUAL( twin.DuplicateKeys().size(), 1u );

    // An action the key sequence runs must be registered too
    UNREGISTERED_ACTION unregistered;
    MENU_DEF            faulty = M::Submenu(
            wxEmptyString, { M::Submenu( 'T', wxS( "&Test" ),
                                         { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ).ByKey( unregistered ) } ) } );

    std::vector<wxString> messages = faulty.UnresolvedActions( ACTION_MANAGER::GetActionList() );

    BOOST_REQUIRE_EQUAL( messages.size(), 1u );
    BOOST_CHECK( messages[0].Contains( wxS( "key sequence" ) ) );

    // The menus leave it out
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping the menus of the test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr );

    std::unique_ptr<ACTION_MENU> menu( BuildActionMenu( bar.m_children[0], nullptr ) );

    BOOST_CHECK_EQUAL( menu->GetMenuItemCount(), 2u ); // Undo and Zoom In
    BOOST_CHECK( menu->FindItem( ACTIONS::redo.GetUIId() ) == nullptr );

    std::unique_ptr<CONDITIONAL_MENU> conditional( BuildConditionalMenu( bar.m_children[0], nullptr ) );
    SELECTION                         selection;

    conditional->Evaluate( selection );
    BOOST_CHECK_EQUAL( conditional->GetMenuItemCount(), 2u );
}


BOOST_AUTO_TEST_CASE( TheConditionalMenuKeepsEachEntrysCondition )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    using M = MENU_DEF;

    bool isRedoShown = false;

    MENU_DEF tree = M::Submenu(
            'T', wxS( "&Test" ),
            { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
              M::Item( wxS( "&Redo" ), ACTIONS::redo,
                       [&]( const SELECTION& )
                       {
                           return isRedoShown;
                       } ),
              M::Separator(),
              M::Submenu( wxS( "&More" ),
                          []( const SELECTION& )
                          {
                              return false;
                          },
                          { M::Item( 'T', wxS( "Cu&t" ), ACTIONS::cut ) } ),
              M::Submenu( 'O', wxS( "&Other" ), { M::CheckItem( 'C', wxS( "&Copy" ), ACTIONS::copy ) } ) } );

    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( tree, nullptr ) );
    SELECTION                         selection;

    menu->Evaluate( selection );

    // Every entry in its place (#932): Redo and More fail their conditions, so they are disabled, not left out. A
    // conditional menu shows each action under the action's own label, so the entries are told apart by their ids.
    BOOST_REQUIRE_EQUAL( menu->GetMenuItemCount(), 5u );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 0 )->GetId(), ACTIONS::undo.GetUIId() );
    BOOST_CHECK( menu->FindItemByPosition( 0 )->IsEnabled() );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 1 )->GetId(), ACTIONS::redo.GetUIId() );
    BOOST_CHECK( !menu->FindItemByPosition( 1 )->IsEnabled() );
    BOOST_CHECK( menu->FindItemByPosition( 2 )->IsSeparator() );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 3 )->GetItemLabel(), wxS( "&More" ) );
    BOOST_CHECK( !menu->FindItemByPosition( 3 )->IsEnabled() );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 4 )->GetItemLabel(), wxS( "&Other" ) );
    BOOST_CHECK( menu->FindItemByPosition( 4 )->IsEnabled() );

    isRedoShown = true;
    menu->Evaluate( selection );

    BOOST_REQUIRE_EQUAL( menu->GetMenuItemCount(), 5u );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 1 )->GetId(), ACTIONS::redo.GetUIId() );
    BOOST_CHECK( menu->FindItemByPosition( 1 )->IsEnabled() );
    BOOST_CHECK( !menu->FindItemByPosition( 3 )->IsEnabled() );
}


/**
 * A right-click slot finds the submenu that fills it by the slot's name, never by the title, which a translation or a
 * new wording can change (#808). A clone, as a shown menu is, keeps the name.
 */
BOOST_AUTO_TEST_CASE( ASlotFindsItsSubmenuByNameNotTitle )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    using M = MENU_DEF;

    auto unit = std::make_shared<ACTION_MENU>( true );
    unit->SetTitle( wxS( "Unite du symbole" ) ); // translated: matches neither the slot's label nor its name
    unit->SetSlotName( "Symbol Unit" );

    auto helpers = std::make_shared<ACTION_MENU>( true );
    helpers->SetTitle( wxS( "Symbol Unit" ) ); // the slot's label, but no slot name: not the slot's submenu

    std::vector<std::shared_ptr<ACTION_MENU>> subMenus = { helpers, unit };

    BOOST_CHECK( FindSlotSubMenu( subMenus, M::Slot( wxS( "Symbol Unit" ), "Symbol Unit" ) ) == unit.get() );

    std::unique_ptr<ACTION_MENU> clone( unit->Clone() );
    BOOST_CHECK_EQUAL( clone->GetSlotName(), std::string( "Symbol Unit" ) );

    // No submenu carries the name: nothing is shown, and a build with wx assertions says so
    M missing = M::Slot( wxS( "Body Style" ), "Body Style" );

#if wxDEBUG_LEVEL > 0
    CHECK_WX_ASSERT( FindSlotSubMenu( subMenus, missing ) );
#else
    BOOST_CHECK( !FindSlotSubMenu( subMenus, missing ) );
#endif
}


/**
 * The Preferences item at the end of an editor's Tools menu, and the separator before it, are left out of the menus on
 * macOS, where wxWidgets moves a Preferences item into the application menu; the item stays for its keys (#824).
 */
BOOST_AUTO_TEST_CASE( PreferencesAtTheEndOfToolsIsKeyOnlyOnMacOS )
{
    using M = MENU_DEF;

    M separator = M::Separator().When( M::IsNotMacOS );
    M item = M::Slot( 'P', wxS( "&Preferences..." ), "preferences" ).KeyOnlyOnMacOS();

#ifdef __WXMAC__
    BOOST_CHECK( !M::IsNotMacOS() );
    BOOST_CHECK( !separator.IsAvailable() );
    BOOST_CHECK( item.m_isKeyOnly );
#else
    BOOST_CHECK( M::IsNotMacOS() );
    BOOST_CHECK( separator.IsAvailable() );
    BOOST_CHECK( !item.m_isKeyOnly );
#endif

    // Nothing else about the entry changes
    BOOST_CHECK_EQUAL( item.m_label, wxS( "&Preferences..." ) );
    BOOST_CHECK_EQUAL( item.m_slot, std::string( "preferences" ) );
}


BOOST_AUTO_TEST_CASE( AnEntrysKeyIsTheOneItGives )
{
    using M = MENU_DEF;

    BOOST_CHECK( M::Item( 'r', wxS( "&Run" ), ACTIONS::undo ).Key() == 'R' ); // given in either case, read upper
    BOOST_CHECK( M::Item( 'S', wxS( "&Run" ), ACTIONS::undo ).Key() == 'S' ); // the given key wins over the label
    BOOST_CHECK( M::Item( wxS( "&Run" ), ACTIONS::undo ).Key() == 0 );        // none given: none, whatever it marks
    BOOST_CHECK( M::Item( wxS( "&Run" ), ACTIONS::undo ).Mnemonic() == 'R' );
    BOOST_CHECK( M::Item( wxS( "Run" ), ACTIONS::undo ).Key() == 0 );
    BOOST_CHECK( M::CheckItem( 'V', wxS( "x" ), ACTIONS::copy ).Key() == 'V' );
    BOOST_CHECK( M::CheckItem( 'V', wxS( "x" ), ACTIONS::copy ).m_isCheck );
    BOOST_CHECK( M::Submenu( 'F', wxS( "x" ), { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ) } ).Key() == 'F' );
    BOOST_CHECK( M::Item( '3', wxS( "x" ), ACTIONS::undo ).Key() == '3' );
    BOOST_CHECK( M::Slot( 'R', wxS( "Open &Recent" ), "recent" ).Key() == 'R' );
    BOOST_CHECK( M::Slot( 'R', wxS( "Open &Recent" ), "recent" ).IsSlot() );
    BOOST_CHECK( M::Slot( wxS( "Open &Recent" ), "recent" ).Key() == 0 );

    // The copies the tree is made of keep the key
    BOOST_CHECK( M::Item( 'Q', wxS( "x" ), ACTIONS::undo ).KeyOnly().Key() == 'Q' );
    BOOST_CHECK( M::Item( 'Q', wxS( "x" ), ACTIONS::undo ).ByKey( ACTIONS::redo ).Key() == 'Q' );
    BOOST_CHECK( M::Item( 'Q', wxS( "x" ), ACTIONS::undo ).When( M::IsNotMacOS ).Key() == 'Q' );
    BOOST_CHECK( M::Item( 'Q', wxS( "x" ), ACTIONS::undo ).Generated().Key() == 'Q' );
}


BOOST_AUTO_TEST_CASE( AShownLabelIsMarkedForTheKey )
{
    auto marked = []( const wchar_t* aShown, wxUniChar aKey )
    {
        return MENU_DEF::MarkLabel( wxString( aShown ), aKey );
    };

    // A marker already on the key's letter stays, in either case
    BOOST_CHECK_EQUAL( marked( L"&File", 'F' ), wxS( "&File" ) );
    BOOST_CHECK_EQUAL( marked( L"&file", 'F' ), wxS( "&file" ) );
    BOOST_CHECK_EQUAL( marked( L"&File", 'f' ), wxS( "&File" ) );
    BOOST_CHECK_EQUAL( marked( L"&3D Viewer", '3' ), wxS( "&3D Viewer" ) );
    BOOST_CHECK_EQUAL( marked( L"Fix &file", 'F' ), wxS( "Fix &file" ) ); // not moved to an earlier word

    // A marker on another letter moves to the first letter that is the key and starts a word
    BOOST_CHECK_EQUAL( marked( L"Open &File", 'O' ), wxS( "&Open File" ) );
    BOOST_CHECK_EQUAL( marked( L"&Self Fit", 'F' ), wxS( "Self &Fit" ) );
    BOOST_CHECK_EQUAL( marked( L"Self fit", 'F' ), wxS( "Self &fit" ) );
    BOOST_CHECK_EQUAL( marked( L"Zoom (fit)", 'F' ), wxS( "Zoom (&fit)" ) );

    // else to the first letter that is the key, else the key is shown after the text, as translations do
    BOOST_CHECK_EQUAL( marked( L"&Leaf", 'F' ), wxS( "Lea&f" ) );
    BOOST_CHECK_EQUAL( marked( L"&Datei", 'F' ), wxS( "Datei (&F)" ) );

    // A literal ampersand is not a marker and not a letter
    BOOST_CHECK_EQUAL( marked( L"Save && Close", 'C' ), wxS( "Save && &Close" ) );
    BOOST_CHECK_EQUAL( marked( L"Save && &Close", 'C' ), wxS( "Save && &Close" ) );
    BOOST_CHECK_EQUAL( marked( L"A && B", 'X' ), wxS( "A && B (&X)" ) );

    // The text after a tab is the menu's right-hand column, never marked even when the key is there
    BOOST_CHECK_EQUAL( marked( L"&Run\tF", 'F' ), wxS( "Run (&F)\tF" ) );
    BOOST_CHECK_EQUAL( marked( L"Fi&t\tCtrl+F", 'F' ), wxS( "&Fit\tCtrl+F" ) );
    BOOST_CHECK_EQUAL( marked( L"&Fit\tCtrl+F", 'F' ), wxS( "&Fit\tCtrl+F" ) );

    // No key: the markers are taken out, a literal ampersand stays
    BOOST_CHECK_EQUAL( marked( L"&Copy", 0 ), wxS( "Copy" ) );
    BOOST_CHECK_EQUAL( marked( L"Save && &Close\tS", 0 ), wxS( "Save && Close\tS" ) );
    BOOST_CHECK_EQUAL( marked( L"", 'F' ), wxS( " (&F)" ) );

    // An entry marks for its own key
    MENU_DEF translated = MENU_DEF::Item( 'F', wxS( "&Datei" ), ACTIONS::undo );

    BOOST_CHECK_EQUAL( translated.MarkedLabel( translated.m_label ), wxS( "Datei (&F)" ) );
}


BOOST_AUTO_TEST_CASE( TheChecksReadTheKeyNotTheLabel )
{
    using M = MENU_DEF;

    // Labels that mark different letters, keys that clash
    MENU_DEF clash = M::Submenu( wxEmptyString, { M::Submenu( 'E', wxS( "x" ),
                                                              { M::Item( 'C', wxS( "&Alpha" ), ACTIONS::undo ),
                                                                M::Item( 'C', wxS( "&Beta" ), ACTIONS::redo ) } ) } );

    BOOST_CHECK_EQUAL( clash.DuplicateKeys().size(), 1u );
    BOOST_CHECK( clash.EntriesWithoutKey().empty() ); // "x" marks nothing, but the key is given

    // Labels that mark the same letter, keys that differ
    MENU_DEF distinct =
            M::Submenu( wxEmptyString, { M::Submenu( 'E', wxS( "&Edit" ),
                                                     { M::Item( 'A', wxS( "&Same" ), ACTIONS::undo ),
                                                       M::Item( 'B', wxS( "&Same" ), ACTIONS::redo ) } ) } );

    BOOST_CHECK( distinct.DuplicateKeys().empty() );

    // An entry with neither has no key
    MENU_DEF keyless = M::Submenu( wxEmptyString,
                                   { M::Submenu( 'E', wxS( "x" ), { M::Item( wxS( "Plain" ), ACTIONS::undo ) } ) } );

    BOOST_REQUIRE_EQUAL( keyless.EntriesWithoutKey().size(), 1u );
    BOOST_CHECK( keyless.EntriesWithoutKey()[0].Contains( wxS( "Plain" ) ) );

    // A label's marker is no key: an entry that marks a letter and gives no key has none
    MENU_DEF marked = M::Submenu( wxEmptyString,
                                  { M::Submenu( 'E', wxS( "x" ), { M::Item( wxS( "&Marked" ), ACTIONS::undo ) } ) } );

    BOOST_REQUIRE_EQUAL( marked.EntriesWithoutKey().size(), 1u );
    BOOST_CHECK( marked.EntriesWithoutKey()[0].Contains( wxS( "Marked" ) ) );

    // A slot with a key clashes like any entry; one without is in no clash
    MENU_DEF slots = M::Submenu( wxEmptyString, { M::Submenu( 'F', wxS( "x" ),
                                                              { M::Item( 'R', wxS( "&Revert" ), ACTIONS::undo ),
                                                                M::Slot( 'R', wxS( "Open &Recent" ), "recent" ),
                                                                M::Slot( wxS( "&Revisions" ), "revisions" ) } ) } );

    BOOST_REQUIRE_EQUAL( slots.DuplicateKeys().size(), 1u );
    BOOST_CHECK( slots.DuplicateKeys()[0].Contains( wxS( "Open &Recent" ) ) );
    BOOST_CHECK( !slots.DuplicateKeys()[0].Contains( wxS( "Revisions" ) ) );

    // A slot needs a key like any entry, unless it is generated (#975)
    BOOST_REQUIRE_EQUAL( slots.EntriesWithoutKey().size(), 1u );
    BOOST_CHECK( slots.EntriesWithoutKey()[0].Contains( wxS( "Revisions" ) ) );
    BOOST_CHECK( M::Submenu( wxEmptyString, { M::Slot( wxS( "Modes" ), "modes" ).Generated() } )
                         .EntriesWithoutKey()
                         .empty() );
}


BOOST_AUTO_TEST_CASE( AGeneratedEntryNeedsNoKey )
{
    using M = MENU_DEF;

    // Entries made from data at run time, like Place > Constraints, take no key; the others still need one
    M constraints = M::Submenu( 'N', wxS( "Co&nstraints" ), {} );
    constraints.m_children.push_back( M::Item( wxS( "Parallel" ), ACTIONS::undo ).Generated() );
    constraints.m_children.push_back( M::Item( wxS( "Plain" ), ACTIONS::redo ) );

    MENU_DEF bar = M::Submenu( wxEmptyString, { M::Submenu( 'P', wxS( "&Place" ), { constraints } ) } );

    std::vector<wxString> keyless = bar.EntriesWithoutKey();

    BOOST_REQUIRE_EQUAL( keyless.size(), 1u );
    BOOST_CHECK( keyless[0].Contains( wxS( "Plain" ) ) );

    // Generated() changes nothing else about the entry
    const MENU_DEF generated = M::Item( wxS( "Parallel" ), ACTIONS::undo ).Generated();

    BOOST_CHECK( generated.m_isGenerated );
    BOOST_CHECK( !M::Item( wxS( "Parallel" ), ACTIONS::undo ).m_isGenerated );
    BOOST_CHECK( generated.m_action == &ACTIONS::undo );
    BOOST_CHECK_EQUAL( generated.m_label, wxS( "Parallel" ) );
}


BOOST_AUTO_TEST_CASE( ALabelThatDoesNotMarkItsKeyIsFound )
{
    using M = MENU_DEF;

    BOOST_CHECK( syntheticBar().LabelsMarkTheirKeys().empty() );

    MENU_DEF bar = M::Submenu( wxEmptyString,
                               { M::Submenu( 'E', wxS( "&Edit" ),
                                             { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),          // marks its key
                                               M::Item( 'X', wxS( "&Copy" ), ACTIONS::copy ),          // marks another
                                               M::Item( 'S', wxS( "Paste Special" ), ACTIONS::paste ), // has it
                                               M::Separator(), M::Slot( wxS( "&Language" ), "languages" ) } ) } );

    std::vector<wxString> messages = bar.LabelsMarkTheirKeys();

    BOOST_REQUIRE_EQUAL( messages.size(), 2u );
    BOOST_CHECK( messages[0].Contains( wxS( "\"Copy (&X)\"" ) ) );
    BOOST_CHECK( messages[1].Contains( wxS( "\"Paste &Special\"" ) ) );
    BOOST_CHECK_EQUAL( MENU_TREE_CHECKS::KeyProblems( bar, 1 ).size(), 2u );
}


BOOST_AUTO_TEST_CASE( ALabelThatLacksItsKeysLetterIsShownWithTheKeyApart )
{
    using M = MENU_DEF;

    // A key that is no letter of the label's words, like Cross Select Mode's X or Document Tabs' K (#975): the label
    // marks nothing, and the menus show " (&K)" after it, so the label passes
    MENU_DEF bar = M::Submenu( wxEmptyString,
                               { M::Submenu( 'T', wxS( "&Tools" ),
                                             { M::Item( 'X', wxS( "Cross Select Mode" ), ACTIONS::undo ),
                                               M::Item( 'K', wxS( "Document Tabs\tCtrl+T" ), ACTIONS::redo ) } ) } );

    BOOST_CHECK( bar.LabelsMarkTheirKeys().empty() );
    BOOST_CHECK( MENU_TREE_CHECKS::KeyProblems( bar, 1 ).empty() );
    BOOST_CHECK_EQUAL( bar.m_children[0].m_children[0].MarkedLabel( wxS( "Cross Select Mode" ) ),
                       wxS( "Cross Select Mode (&X)" ) );
    BOOST_CHECK_EQUAL( bar.m_children[0].m_children[1].MarkedLabel( wxS( "Document Tabs\tCtrl+T" ) ),
                       wxS( "Document Tabs (&K)\tCtrl+T" ) );

    // The letter in the label but unmarked, or another letter marked, is still found
    MENU_DEF wrong =
            M::Submenu( wxEmptyString, { M::Submenu( 'T', wxS( "&Tools" ),
                                                     { M::Item( 'S', wxS( "Cross Select Mode" ), ACTIONS::undo ),
                                                       M::Item( 'K', wxS( "&Document Tabs" ), ACTIONS::redo ) } ) } );

    std::vector<wxString> messages = wrong.LabelsMarkTheirKeys();

    BOOST_REQUIRE_EQUAL( messages.size(), 2u );
    BOOST_CHECK( messages[0].Contains( wxS( "\"Cross &Select Mode\"" ) ) );
    BOOST_CHECK( messages[1].Contains( wxS( "\"Document Tabs (&K)\"" ) ) );
}


BOOST_AUTO_TEST_CASE( TheEngineAndTheHintsReadTheKey )
{
    using M = MENU_DEF;

    MENU_DEF bar = M::Submenu( wxEmptyString,
                               { M::Submenu( 'E', wxS( "x" ), { M::Item( 'Q', wxS( "x" ), ACTIONS::undo ) } ) } );

    const MENU_DEF* menu = KEY_SEQUENCE::FindRoot( bar, 'E' );

    BOOST_REQUIRE( menu );
    BOOST_CHECK( KEY_SEQUENCE::FindChild( *menu, 'Q' ) == &menu->m_children[0] );
    BOOST_CHECK( KEY_SEQUENCE::FindChild( *menu, 'X' ) == nullptr );
    BOOST_CHECK( KEY_SEQUENCE::Resolve( bar, { 'E', 'Q' } ) == &menu->m_children[0] );

    BOOST_CHECK_EQUAL( MENU_DEF::WithLetterHints( *menu ).m_children[0].m_label, wxS( "x\tQ" ) );
}


BOOST_AUTO_TEST_CASE( ATreeWithGivenKeysIsTypedAgainWithItsLabelsReplaced )
{
    using M = MENU_DEF;

    BOOST_CHECK( !MENU_TREE_CHECKS::HasGivenKeys( M::Submenu(
            wxEmptyString, { M::Submenu( wxS( "&Edit" ), { M::Item( wxS( "&Undo" ), ACTIONS::undo ) } ) } ) ) );

    MENU_DEF bar = M::Submenu( wxEmptyString, { M::Submenu( 'E', wxS( "&Edit" ),
                                                            { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ),
                                                              M::Item( wxS( "&Redo" ), ACTIONS::redo ) } ) } );

    BOOST_CHECK( MENU_TREE_CHECKS::HasGivenKeys( bar ) );

    MENU_DEF        replaced = MENU_TREE_CHECKS::WithGivenKeyLabelsReplaced( bar );
    const MENU_DEF& edit = replaced.m_children[0];

    BOOST_CHECK_EQUAL( edit.m_label, wxS( "x" ) );
    BOOST_CHECK( edit.Key() == 'E' );
    BOOST_CHECK_EQUAL( edit.m_children[0].m_label, wxS( "x" ) );
    BOOST_CHECK( edit.m_children[0].Key() == 'U' );
    BOOST_CHECK_EQUAL( edit.m_children[1].m_label, wxS( "&Redo" ) ); // no key given: its label stays
    BOOST_CHECK( edit.m_children[1].Key() == 0 );

    // A sequence through given keys runs its action, and runs it again in the replaced tree, where a key read from a
    // label would select nothing
    std::vector<MENU_TREE_ROW>       rows( 20, MENU_TREE_ROW{ "E U", "common.Interactive.undo", true } );
    MENU_TREE_CHECKS::SEQUENCE_ROOTS roots = { { &ACTIONS::sequenceEdit, 'E' } };

    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::SequenceProblems( bar, roots, rows ), "E U runs Undo" );
}


BOOST_AUTO_TEST_CASE( TheMenusShowEachLabelMarkedForItsKey )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    using M = MENU_DEF;

    // A translation whose markers are elsewhere, or missing: the menus mark the entries' own keys
    MENU_DEF file = M::Submenu( 'F', wxS( "&Datei" ),
                                { M::Item( 'U', wxS( "&Zuruck" ), ACTIONS::undo ),
                                  M::Item( 'H', wxS( "x" ), ACTIONS::redo )
                                          .WithCaption(
                                                  []( TOOL_MANAGER* )
                                                  {
                                                      return wxString( wxS( "&Shelve 8" ) );
                                                  } ) } );

    std::unique_ptr<ACTION_MENU> menu( BuildActionMenu( file, nullptr ) );

    BOOST_CHECK_EQUAL( menu->GetTitle(), wxS( "Datei (&F)" ) );
    BOOST_REQUIRE_EQUAL( menu->GetMenuItemCount(), 2u );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 0 )->GetItemLabel().BeforeFirst( '\t' ), wxS( "Z&uruck" ) );
    BOOST_CHECK_EQUAL( menu->FindItemByPosition( 1 )->GetItemLabel().BeforeFirst( '\t' ), wxS( "S&helve 8" ) );
}


BOOST_AUTO_TEST_SUITE_END()

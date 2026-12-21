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

#include <interaction/sch_context_menu.h>
#include <interaction/sch_menus.h>
#include <sch_line.h>
#include <sch_sheet.h>
#include <sch_symbol.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/conditional_menu.h>
#include <tools/sch_actions.h>
#include <tools/sch_selection.h>

#include "../common/context_menu_checks.h"
#include "../common/menu_tree_checks.h"

// The schematic editor's right-click tree (Altium-style note, #menus-as-data, and
// altium-style-history.md#right-click-menus)

using namespace CONTEXT_MENU_CHECKS;

namespace
{
/// The tools' sources that put actions into the idle context menu, and the menus of a command they also fill
const std::vector<STOCK_MENU_SOURCE>& stockSources()
{
    static const std::vector<STOCK_MENU_SOURCE> sources = {
        { "sch/tools/sch_selection_tool.cpp", {} },    { "sch/tools/sch_edit_tool.cpp", { "moveMenu", "drawMenu" } },
        { "sch/tools/sch_align_tool.cpp", {} },        { "sch/tools/sch_inspection_tool.cpp", {} },
        { "sch/tools/sch_move_tool.cpp", {} },         { "sch/tools/sch_point_editor.cpp", {} },
        { "include/tool/edit_table_tool_base.h", {} }, { "common/tool/group_tool.cpp", {} },
        { "common/tool/grid_menu.cpp", {} },
    };

    return sources;
}


const std::vector<std::string>& definitionFiles()
{
    static const std::vector<std::string> files = { "common/tool/actions.cpp", "sch/tools/sch_actions.cpp" };
    return files;
}


/// What KiCad appends to every context menu and the tree leaves out on purpose
const std::vector<MENU_DROP>& deliberateDrops()
{
    static const std::vector<MENU_DROP> drops = {
        { "ACTIONS::gridOrigin",
          "the Grid submenu is dropped (keys G and V); the origin is set with Edit, Origin, Set" },
        { "SCH_ACTIONS::symbolProperties", "shown in the symbol editor only, which keeps KiCad's menus" },
        { "SCH_ACTIONS::pinTable", "shown in the symbol editor only, which keeps KiCad's menus" },
    };

    return drops;
}


/// Actions of a submenu that KiCad's tool builds at run time and the tree shows as it is (a slot): the tree has no entry
const std::vector<MENU_DROP>& reachedByShared()
{
    static const std::vector<MENU_DROP> shared = {
        { "SCH_ACTIONS::createNetChain", "the Net Chain submenu is shown as the selection tool builds it" },
        { "SCH_ACTIONS::highlightNetChain", "the Net Chain submenu is shown as the selection tool builds it" },
        { "SCH_ACTIONS::removeFromNetChain", "the Net Chain submenu is shown as the selection tool builds it" },
        { "SCH_ACTIONS::nameNetChain", "the Net Chain submenu is shown as the selection tool builds it" },
        { "SCH_ACTIONS::createNetChainBetweenPins", "the Net Chain submenu is shown as the selection tool builds it" },
    };

    return shared;
}


/// Stands in for the submenu the line tool builds for Unfold from Bus, which looks for a bus under the cursor each time
/// it is updated and, on finding the selection holds something else, empties the selection. This one only counts.
class UPDATE_COUNTING_MENU : public ACTION_MENU
{
public:
    UPDATE_COUNTING_MENU( int* aUpdateCount ) :
            ACTION_MENU( false ),
            m_updateCount( aUpdateCount )
    {
    }

protected:
    ACTION_MENU* create() const override { return new UPDATE_COUNTING_MENU( m_updateCount ); }

    void update() override { ++*m_updateCount; }

private:
    int* m_updateCount;
};
} // namespace


BOOST_AUTO_TEST_SUITE( SchContextMenuTree )


BOOST_AUTO_TEST_CASE( TheTreeBuildsAndEveryActionIsRegistered )
{
    MENU_DEF tree = SchContextMenu( nullptr, nullptr );

    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( tree, 100 ),
                                        "every action of the schematic right-click tree is registered" );
}


BOOST_AUTO_TEST_CASE( TheTopLevelFollowsTheNote )
{
    MENU_DEF tree = SchContextMenu( nullptr, nullptr );

    BOOST_REQUIRE_GT( tree.m_children.size(), 10u );

    // First and last
    BOOST_CHECK( tree.m_children.front().m_action == &ACTIONS::find );
    BOOST_CHECK( tree.m_children[1].m_action == &SCH_ACTIONS::clearHighlight );
    BOOST_CHECK( tree.m_children.back().m_action == &SCH_ACTIONS::properties );
    BOOST_CHECK( tree.m_children[2].m_action == &SCH_ACTIONS::findSimilarFromSelection );
    BOOST_CHECK( tree.m_children[3].IsSeparator() );

    // The submenus keep the note's order: Altium's own, then KiCad's for their kind, then Align
    std::vector<wxString> order;

    for( const MENU_DEF& entry : tree.m_children )
    {
        if( entry.IsSubmenu() )
            order.push_back( entry.m_label );
    }

    auto position = [&]( const wxString& aLabel )
    {
        auto found = std::find( order.begin(), order.end(), aLabel );
        BOOST_REQUIRE_MESSAGE( found != order.end(), aLabel << " is missing" );
        return found - order.begin();
    };

    BOOST_CHECK_LT( position( "Place" ), position( "Part Actions" ) );
    BOOST_CHECK_LT( position( "Part Actions" ), position( "Sheet Symbol Actions" ) );
    BOOST_CHECK_LT( position( "Sheet Symbol Actions" ), position( "Sheet Actions" ) );
    BOOST_CHECK_LT( position( "Sheet Actions" ), position( "Pin Actions" ) );
    BOOST_CHECK_LT( position( "Pin Actions" ), position( "Wire Actions" ) );
    BOOST_CHECK_LT( position( "Wire Actions" ), position( "Port Actions" ) );
    BOOST_CHECK_LT( position( "Port Actions" ), position( "Align" ) );
    BOOST_CHECK_LT( position( "Align" ), position( "Unions" ) );
}


BOOST_AUTO_TEST_CASE( TheSubmenusOpenForTheirKindOfObject )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( SchContextMenu( nullptr, nullptr ), nullptr ) );

    SCH_SYMBOL symbol;
    SCH_SYMBOL otherSymbol;
    SCH_SHEET  sheet;
    SCH_LINE   wire( VECTOR2I( 0, 0 ), LAYER_WIRE );

    // Nothing selected: every entry in its place, the ones that need a selection disabled (#932)
    SCH_SELECTION selection;
    menu->Evaluate( selection );

    BOOST_CHECK( EnabledSubmenu( *menu, "Place" ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Part Actions" ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Sheet Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Sheet Symbol Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Wire Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Pin Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Align" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Unions" ) );
    BOOST_CHECK( IsEnabledAction( *menu, ACTIONS::find ) );
    BOOST_CHECK( IsEnabledAction( *menu, ACTIONS::cut ) );
    BOOST_CHECK( IsDisabledAction( *menu, SCH_ACTIONS::properties ) );
    BOOST_CHECK( IsDisabledAction( *menu, SCH_ACTIONS::drawWire ) );

    // A symbol: Part Actions has its symbol-only entries
    selection.Add( &symbol );
    menu->Evaluate( selection );

    wxMenu* partActions = EnabledSubmenu( *menu, "Part Actions" );
    BOOST_REQUIRE( partActions );
    BOOST_CHECK( IsEnabledAction( *partActions, SCH_ACTIONS::updateSymbol ) );
    BOOST_CHECK( IsEnabledAction( *partActions, SCH_ACTIONS::editWithLibEdit ) );
    BOOST_CHECK( IsEnabledAction( *menu, SCH_ACTIONS::properties ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Wire Actions" ) );

    // Align and Unions open with any selection, and Align's entries that need two items are enabled with the second
    BOOST_CHECK( EnabledSubmenu( *menu, "Align" ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Unions" ) );
    BOOST_CHECK( IsDisabledAction( *EnabledSubmenu( *menu, "Align" ), SCH_ACTIONS::alignLeft ) );
    BOOST_CHECK( IsEnabledAction( *EnabledSubmenu( *menu, "Align" ), SCH_ACTIONS::alignToGrid ) );

    selection.Add( &otherSymbol );
    menu->Evaluate( selection );
    BOOST_CHECK( IsEnabledAction( *EnabledSubmenu( *menu, "Align" ), SCH_ACTIONS::alignLeft ) );

    // A sheet symbol
    SCH_SELECTION sheetSelection;
    sheetSelection.Add( &sheet );
    menu->Evaluate( sheetSelection );

    wxMenu* sheetActions = EnabledSubmenu( *menu, "Sheet Symbol Actions" );
    BOOST_REQUIRE( sheetActions );
    BOOST_CHECK( IsEnabledAction( *sheetActions, SCH_ACTIONS::enterSheet ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Wire Actions" ) );

    // A wire: Wire Actions, and Altium's Wire entry that starts one there
    SCH_SELECTION wireSelection;
    wireSelection.Add( &wire );
    menu->Evaluate( wireSelection );

    wxMenu* wireActions = EnabledSubmenu( *menu, "Wire Actions" );
    BOOST_REQUIRE( wireActions );
    BOOST_CHECK( IsEnabledAction( *wireActions, SCH_ACTIONS::breakWire ) );
    BOOST_CHECK( IsEnabledAction( *menu, SCH_ACTIONS::drawWire ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Sheet Symbol Actions" ) );
}


/**
 * A right-click on a wire emptied the selection, so the menu came up as the empty sheet's: the Unfold from Bus submenu
 * was shown for any wire, and updating it trims the selection to buses. It is shown, and so updated, for a bus only.
 */
BOOST_AUTO_TEST_CASE( UnfoldFromBusIsUpdatedForABusAndNeverForAWire )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr );

    int                  updateCount = 0;
    UPDATE_COUNTING_MENU unfoldMenu( &updateCount );
    unfoldMenu.SetTitle( wxGetTranslation( wxString::FromUTF8( SCH_CONTEXT_SLOT::BUS_UNFOLD ) ) );
    unfoldMenu.SetSlotName( SCH_CONTEXT_SLOT::BUS_UNFOLD );

    // As the selection tool's filler does, by slot name (#808)
    CONDITIONAL_SLOT_FILLER fillSlot = [&]( const MENU_DEF& aSlot ) -> ACTION_MENU*
    {
        return aSlot.m_slot == unfoldMenu.GetSlotName() ? &unfoldMenu : nullptr;
    };

    std::unique_ptr<CONDITIONAL_MENU> menu(
            BuildConditionalMenu( SchContextMenu( nullptr, nullptr ), nullptr, fillSlot ) );

    SCH_LINE wire( VECTOR2I( 0, 0 ), LAYER_WIRE );
    SCH_LINE bus( VECTOR2I( 0, 0 ), LAYER_BUS );

    // What showing the menu does: evaluate it for the selection, then update every submenu
    auto show = [&]( EDA_ITEM& aItem )
    {
        SCH_SELECTION selection;
        selection.Add( &aItem );
        menu->Evaluate( selection );
        menu->UpdateAll();
    };

    show( wire );
    BOOST_CHECK_EQUAL( updateCount, 0 );
    BOOST_CHECK( EnabledSubmenu( *menu, "Wire Actions" ) );

    show( bus );
    BOOST_CHECK_GT( updateCount, 0 );
}


/// Every entry keeps its position whatever is selected (#932): the top level is the tree's own list each time
BOOST_AUTO_TEST_CASE( EveryEntryKeepsItsPlaceForEverySelection )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr );

    const MENU_DEF                    tree = SchContextMenu( nullptr, nullptr );
    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( tree, nullptr ) );
    const std::vector<std::string>    expected = TreeEntryNames( tree, false );

    SCH_SYMBOL symbol;
    SCH_SHEET  sheet;
    SCH_LINE   wire( VECTOR2I( 0, 0 ), LAYER_WIRE );

    SCH_SELECTION nothing;
    SCH_SELECTION onSymbol;
    onSymbol.Add( &symbol );
    SCH_SELECTION onSheet;
    onSheet.Add( &sheet );
    SCH_SELECTION onWire;
    onWire.Add( &wire );

    for( const SCH_SELECTION* selection : { &nothing, &onSymbol, &onSheet, &onWire } )
    {
        menu->Evaluate( *selection );

        const std::vector<std::string> actual = MenuEntryNames( *menu, tree );
        BOOST_CHECK_EQUAL_COLLECTIONS( actual.begin(), actual.end(), expected.begin(), expected.end() );
    }
}


BOOST_AUTO_TEST_CASE( NothingKiCadsOwnRightClickOffersIsLost )
{
    std::map<std::string, std::string> names = NamesByIdentifier( definitionFiles() );

    BOOST_REQUIRE_GT( names.size(), 300u );

    std::set<std::string> stock = StockIdentifiers( stockSources(), names );
    std::set<std::string> altium = TreeIdentifiers( SchContextMenu( nullptr, nullptr ), names );

    BOOST_REQUIRE_GT( stock.size(), 50u );

    for( const std::string& problem : Problems( stock, altium, deliberateDrops(), reachedByShared() ) )
        BOOST_ERROR( problem );
}


BOOST_AUTO_TEST_SUITE_END()

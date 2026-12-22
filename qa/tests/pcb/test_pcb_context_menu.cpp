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

#include <board.h>
#include <drc/drc_item.h>
#include <footprint.h>
#include <interaction/pcb_context_menu.h>
#include <interaction/pcb_menus.h>
#include <netinfo.h>
#include <pad.h>
#include <pcb_marker.h>
#include <pcb_track.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/conditional_menu.h>
#include <tools/pcb_actions.h>
#include <tools/pcb_selection.h>
#include <zone.h>

#include "../common/context_menu_checks.h"
#include "../common/menu_tree_checks.h"

// The PCB editor's right-click tree (Altium-style note, #menus-as-data, and altium-style-history.md#right-click-menus)

using namespace CONTEXT_MENU_CHECKS;

namespace
{
/// The tools' sources that put actions into the idle context menu, and the menus of a command they also fill
const std::vector<STOCK_MENU_SOURCE>& stockSources()
{
    static const std::vector<STOCK_MENU_SOURCE> sources = {
        { "pcb/tools/pcb_selection_tool.cpp", {} },
        { "pcb/tools/board_editor_control.cpp", { "ctxMenu" } },
        { "pcb/generators/via_stitch_tool.cpp", {} },
        { "pcb/tools/align_distribute_tool.cpp", {} },
        { "pcb/tools/constraint_edit_tool.cpp", {} },
        { "pcb/tools/pad_tool.cpp", { "ctxMenu" } },
        { "pcb/tools/multichannel_tool.cpp", {} },
        { "pcb/tools/pcb_point_editor.cpp", {} },
        { "pcb/tools/match_properties_tool.cpp", {} },
        { "pcb/tools/generator_tool.cpp", {} },
        { "pcb/tools/edit_tool.cpp", {} },
        { "pcb/tools/convert_tool.cpp", {} },
        { "pcb/tools/board_inspection_tool.cpp", {} },
        { "include/tool/edit_table_tool_base.h", {} },
        { "common/tool/group_tool.cpp", {} },
        { "common/tool/grid_menu.cpp", {} },
    };

    return sources;
}


const std::vector<std::string>& definitionFiles()
{
    static const std::vector<std::string> files = { "common/tool/actions.cpp", "pcb/tools/pcb_actions.cpp" };
    return files;
}


/// What KiCad appends to every context menu and the tree leaves out on purpose
const std::vector<MENU_DROP>& deliberateDrops()
{
    static const std::vector<MENU_DROP> drops = {
        { "PCB_ACTIONS::skip",
          "shown only inside the Move Individually command, whose menu is left as KiCad builds it" },
        { "ACTIONS::gridOrigin",
          "the Grid submenu is dropped (keys G and V); the origin is set with Edit, Origin, Set" },
    };

    return drops;
}


/// Actions of a submenu that KiCad's tool builds at run time and the tree shows as it is (a slot): the tree has no entry
const std::vector<MENU_DROP>& reachedByShared()
{
    static const std::vector<MENU_DROP> shared = {};

    return shared;
}
} // namespace


BOOST_AUTO_TEST_SUITE( PcbContextMenuTree )


BOOST_AUTO_TEST_CASE( TheTreeBuildsAndEveryActionIsRegistered )
{
    MENU_DEF tree = PcbContextMenu( nullptr, nullptr );

    MENU_TREE_CHECKS::ExpectNoProblems( MENU_TREE_CHECKS::ActionProblems( tree, 100 ),
                                        "every action of the PCB right-click tree is registered" );
}


BOOST_AUTO_TEST_CASE( TheTopLevelFollowsTheNote )
{
    MENU_DEF tree = PcbContextMenu( nullptr, nullptr );

    // The note's first entries, past a Cancel that shows only while a tool is active
    std::vector<const MENU_DEF*> entries;

    for( const MENU_DEF& entry : tree.m_children )
        entries.push_back( &entry );

    BOOST_REQUIRE_GT( entries.size(), 10u );
    BOOST_CHECK( entries[1]->m_action == &PCB_ACTIONS::findSimilarFromSelection );
    BOOST_CHECK( entries[2]->m_action == &PCB_ACTIONS::clearHighlight );
    BOOST_CHECK( entries[3]->IsSeparator() );
    BOOST_CHECK( entries.back()->m_action == &PCB_ACTIONS::properties );

    std::vector<wxString> order;

    for( const MENU_DEF* entry : entries )
    {
        if( entry->IsSubmenu() )
            order.push_back( entry->m_label );
    }

    auto position = [&]( const wxString& aLabel )
    {
        auto found = std::find( order.begin(), order.end(), aLabel );
        BOOST_REQUIRE_MESSAGE( found != order.end(), aLabel << " is missing" );
        return found - order.begin();
    };

    // The object form's fixed order, Altium's own submenus then KiCad's for their kind, then Align
    BOOST_CHECK_LT( position( "Place" ), position( "Unions" ) );
    BOOST_CHECK_LT( position( "Unions" ), position( "Component Actions" ) );
    BOOST_CHECK_LT( position( "Component Actions" ), position( "Polygon Actions" ) );
    BOOST_CHECK_LT( position( "Polygon Actions" ), position( "Net Actions" ) );
    BOOST_CHECK_LT( position( "Net Actions" ), position( "Pad Actions" ) );
    BOOST_CHECK_LT( position( "Pad Actions" ), position( "Track Actions" ) );
    BOOST_CHECK_LT( position( "Track Actions" ), position( "Convert" ) );
    BOOST_CHECK_LT( position( "Convert" ), position( "Align" ) );
    BOOST_CHECK_LT( position( "Align" ), position( "Violations" ) );
}


BOOST_AUTO_TEST_CASE( TheFormFollowsWhatIsUnderTheCursor )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr ); // gives every action its id, which a menu entry needs

    const MENU_DEF                    tree = PcbContextMenu( nullptr, nullptr );
    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( tree, nullptr ) );

    BOARD     board;
    PCB_TRACK track( &board );
    FOOTPRINT footprint( &board );
    ZONE      zone( &board );
    PAD       pad( &footprint );

    NETINFO_ITEM net( &board, wxT( "GND" ), 1 );
    track.SetNet( &net );

    // Free space: routing, Place and the clipboard apply; what needs a selection is disabled in its place (#932)
    PCB_SELECTION selection;
    menu->Evaluate( selection );

    BOOST_CHECK( IsEnabledAction( *menu, PCB_ACTIONS::findSimilarFromSelection ) );
    BOOST_CHECK( IsEnabledAction( *menu, PCB_ACTIONS::routeSingleTrack ) );
    BOOST_CHECK( IsEnabledAction( *menu, PCB_ACTIONS::tuneSingleTrack ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Place" ) );
    BOOST_CHECK( IsEnabledAction( *menu, ACTIONS::cut ) );
    BOOST_CHECK( IsDisabledAction( *menu, PCB_ACTIONS::toggleLock ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Component Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Polygon Actions" ) );
    BOOST_CHECK( IsDisabledAction( *menu, PCB_ACTIONS::properties ) );

    // A track with no net has Net Actions disabled
    PCB_TRACK     bareTrack( &board );
    PCB_SELECTION bareTrackSelection;
    bareTrackSelection.Add( &bareTrack );
    menu->Evaluate( bareTrackSelection );
    BOOST_CHECK( IsDisabledEntry( *menu, "Net Actions" ) );

    // A track on a net: Component and Polygon Actions in their places, and Net and Track Actions open
    selection.Add( &track );
    menu->Evaluate( selection );

    BOOST_CHECK( IsDisabledAction( *menu, PCB_ACTIONS::routeSingleTrack ) );
    BOOST_CHECK( IsEnabledAction( *menu, PCB_ACTIONS::toggleLock ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Component Actions" ) );
    BOOST_CHECK( EnabledSubmenu( *menu, "Polygon Actions" ) );

    wxMenu* netActions = EnabledSubmenu( *menu, "Net Actions" );
    BOOST_REQUIRE( netActions );
    BOOST_CHECK( IsEnabledAction( *netActions, PCB_ACTIONS::selectNet ) );

    wxMenu* trackActions = EnabledSubmenu( *menu, "Track Actions" );
    BOOST_REQUIRE( trackActions );
    BOOST_CHECK( IsEnabledAction( *trackActions, PCB_ACTIONS::breakTrack ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Pad Actions" ) );
    BOOST_CHECK( IsEnabledAction( *menu, PCB_ACTIONS::properties ) );

    // A pad with no net, such as an unplated hole, has Net Actions disabled; on a real net they open
    PAD           bare( &footprint );
    PCB_SELECTION bareSelection;
    bareSelection.Add( &bare );
    menu->Evaluate( bareSelection );
    BOOST_CHECK( IsDisabledEntry( *menu, "Net Actions" ) );

    bare.SetNet( &net );
    menu->Evaluate( bareSelection );
    BOOST_CHECK( EnabledSubmenu( *menu, "Net Actions" ) );
    bare.SetNetCode( 0 );

    // A footprint: no net, no track
    PCB_SELECTION footprintSelection;
    footprintSelection.Add( &footprint );
    menu->Evaluate( footprintSelection );

    wxMenu* componentActions = EnabledSubmenu( *menu, "Component Actions" );
    BOOST_REQUIRE( componentActions );
    BOOST_CHECK( IsEnabledAction( *componentActions, PCB_ACTIONS::updateFootprint ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Net Actions" ) );
    BOOST_CHECK( IsDisabledEntry( *menu, "Track Actions" ) );

    // A zone: Polygon Actions has the entries that need one; a track has them disabled in their places
    PCB_SELECTION zoneSelection;
    zoneSelection.Add( &zone );
    menu->Evaluate( zoneSelection );

    wxMenu* polygonActions = EnabledSubmenu( *menu, "Polygon Actions" );
    BOOST_REQUIRE( polygonActions );
    BOOST_CHECK( IsEnabledAction( *polygonActions, PCB_ACTIONS::zoneFill ) );

    PCB_SELECTION trackSelection;
    trackSelection.Add( &track );
    menu->Evaluate( trackSelection );

    polygonActions = EnabledSubmenu( *menu, "Polygon Actions" );
    BOOST_REQUIRE( polygonActions );
    BOOST_CHECK( IsDisabledAction( *polygonActions, PCB_ACTIONS::zoneFill ) );
    BOOST_CHECK( IsEnabledAction( *polygonActions, PCB_ACTIONS::zoneFillAll ) );
}


/// Exclude Marker is enabled for a marker that is not excluded, Remove Exclusion for one that is (#1008)
BOOST_AUTO_TEST_CASE( AMarkersMenuOffersWhatAppliesToIt )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr );

    const MENU_DEF                    tree = PcbContextMenu( nullptr, nullptr );
    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( tree, nullptr ) );

    PCB_MARKER violation( DRC_ITEM::Create( DRCE_CLEARANCE ), VECTOR2I() );
    PCB_MARKER excluded( DRC_ITEM::Create( DRCE_CLEARANCE ), VECTOR2I() );
    excluded.SetExcluded( true );

    PCB_SELECTION selection;
    selection.Add( &violation );
    menu->Evaluate( selection );

    wxMenu* violations = EnabledSubmenu( *menu, "Violations" );
    BOOST_REQUIRE( violations );
    BOOST_CHECK( IsEnabledAction( *violations, ACTIONS::excludeMarker ) );
    BOOST_CHECK( IsDisabledAction( *violations, PCB_ACTIONS::removeExclusion ) );

    PCB_SELECTION excludedSelection;
    excludedSelection.Add( &excluded );
    menu->Evaluate( excludedSelection );

    violations = EnabledSubmenu( *menu, "Violations" );
    BOOST_REQUIRE( violations );
    BOOST_CHECK( IsDisabledAction( *violations, ACTIONS::excludeMarker ) );
    BOOST_CHECK( IsEnabledAction( *violations, PCB_ACTIONS::removeExclusion ) );

    // One of each: both apply, each to its own
    selection.Add( &excluded );
    menu->Evaluate( selection );

    violations = EnabledSubmenu( *menu, "Violations" );
    BOOST_REQUIRE( violations );
    BOOST_CHECK( IsEnabledAction( *violations, ACTIONS::excludeMarker ) );
    BOOST_CHECK( IsEnabledAction( *violations, PCB_ACTIONS::removeExclusion ) );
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

    const MENU_DEF                    tree = PcbContextMenu( nullptr, nullptr );
    std::unique_ptr<CONDITIONAL_MENU> menu( BuildConditionalMenu( tree, nullptr ) );
    const std::vector<std::string>    expected = TreeEntryNames( tree, false );

    BOARD        board;
    PCB_TRACK    track( &board );
    FOOTPRINT    footprint( &board );
    ZONE         zone( &board );
    NETINFO_ITEM net( &board, wxT( "GND" ), 1 );
    track.SetNet( &net );

    PCB_SELECTION nothing;
    PCB_SELECTION onTrack;
    onTrack.Add( &track );
    PCB_SELECTION onFootprint;
    onFootprint.Add( &footprint );
    PCB_SELECTION onZoneAndTrack;
    onZoneAndTrack.Add( &zone );
    onZoneAndTrack.Add( &track );

    for( const PCB_SELECTION* selection : { &nothing, &onTrack, &onFootprint, &onZoneAndTrack } )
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
    std::set<std::string> altium = TreeIdentifiers( PcbContextMenu( nullptr, nullptr ), names );

    BOOST_REQUIRE_GT( stock.size(), 50u );

    for( const std::string& problem : Problems( stock, altium, deliberateDrops(), reachedByShared() ) )
        BOOST_ERROR( problem );
}


BOOST_AUTO_TEST_SUITE_END()

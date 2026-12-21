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

#include <boost/test/unit_test.hpp>

#include <map>
#include <string>

#include <wx/defs.h>

#include <eda_draw_frame.h>
#include <hotkey_defaults.h>
#include <tool/actions.h>
#include <tool/tool_event.h>
#include <tool/ui/toolbar_group_collapse.h>

// The panel keys of the Altium-style default table (Altium-style note, #panels-and-toolbars; step 12 in
// altium-style-history.md#panels-and-toolbars-history).

BOOST_AUTO_TEST_SUITE( PanelHotkeys )

BOOST_AUTO_TEST_CASE( ThePanelActionsAreBoundByTheDefaultTable )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    const std::map<const TOOL_ACTION*, int> expected = {
        { &ACTIONS::showProperties, static_cast<int>( WXK_F11 ) },      // F11: Properties
        { &ACTIONS::showSelectionFilter, static_cast<int>( WXK_F12 ) }, // F12: the selection filter
        { &ACTIONS::showSearch,
          static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_F12 ) }, // Shift+F12: the Search panel
        { &ACTIONS::toggleAllPanes, static_cast<int>( WXK_F4 ) },       // F4: hide and show all panels
        { &ACTIONS::switchPanelFocus,
          static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_F5 ) }, // Shift+F5: focus between a panel and the canvas
    };

    for( const auto& [action, key] : expected )
    {
        auto binding = altium.m_bindings.find( action->GetName() );

        BOOST_REQUIRE_MESSAGE( binding != altium.m_bindings.end(), action->GetName()
                                                                           << " is not in the Altium-style table" );
        BOOST_CHECK_EQUAL( binding->second.first, key );
        BOOST_CHECK_MESSAGE( altium.m_takenKeysByScope.at( "common." ).count( key ),
                             action->GetName() << "'s key is not taken in every editor" );
    }

    // The new actions have no compiled key at all: only the table binds them
    BOOST_CHECK_EQUAL( ACTIONS::showSelectionFilter.GetDefaultHotKey(), 0 );
    BOOST_CHECK_EQUAL( ACTIONS::toggleAllPanes.GetDefaultHotKey(), 0 );
    BOOST_CHECK_EQUAL( ACTIONS::switchPanelFocus.GetDefaultHotKey(), 0 );
    BOOST_CHECK_EQUAL( ACTIONS::showProperties.GetDefaultHotKey(), 0 );
    BOOST_CHECK_EQUAL( ACTIONS::showSearch.GetDefaultHotKey(), MD_CTRL + 'G' );
}


BOOST_AUTO_TEST_CASE( NoPanelKeyIsBoundTwiceInTheAltiumTable )
{
    DEFAULT_HOTKEY_LAYER altium = BuildDefaultHotKeyLayer();

    for( int key : { static_cast<int>( WXK_F4 ), static_cast<int>( WXK_F11 ), static_cast<int>( WXK_F12 ),
                     static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_F12 ),
                     static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_F5 ) } )
    {
        std::vector<std::string> owners;

        for( const auto& [name, keys] : altium.m_bindings )
        {
            if( keys.first == key || keys.second == key )
                owners.push_back( name );
        }

        BOOST_CHECK_MESSAGE( owners.size() == 1, "key " << key << " is bound by " << owners.size() << " actions" );
    }
}


BOOST_AUTO_TEST_CASE( F4IsNoLongerCenterOnCursor )
{
    DEFAULT_HOTKEY_LAYER      altium = BuildDefaultHotKeyLayer();
    const std::pair<int, int> base( static_cast<int>( WXK_F4 ), 0 );

    // Center on Cursor is compiled on F4; the table has that action on Home, so F4 is free for the panels
    BOOST_CHECK_EQUAL( ACTIONS::zoomCenter.GetDefaultHotKey(), static_cast<int>( WXK_F4 ) );
    BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, "common.Control.zoomCenter", base ).first,
                       static_cast<int>( WXK_HOME ) );

    // And an action the table does not name loses F4 to the panels
    BOOST_CHECK_EQUAL( ApplyHotKeyLayer( altium, "common.Control.someOtherAction", base ).first, 0 );
}


BOOST_AUTO_TEST_CASE( AGroupOfFewerThanTwoActionsBecomesAPlainButton )
{
    TOOLBAR_CONFIGURATION config;
    config.AppendGroup( TOOLBAR_GROUP_CONFIG( wxS( "One" ) ).AddAction( ACTIONS::selectAll ) );
    config.AppendGroup( TOOLBAR_GROUP_CONFIG( wxS( "None" ) ) );
    config.AppendGroup(
            TOOLBAR_GROUP_CONFIG( wxS( "Two" ) ).AddAction( ACTIONS::selectAll ).AddAction( ACTIONS::unselectAll ) );

    CollapseSmallToolbarGroups( config );

    std::vector<TOOLBAR_ITEM> items = config.GetToolbarItems();

    BOOST_REQUIRE_EQUAL( items.size(), 2u );
    BOOST_CHECK( items[0].m_Type == TOOLBAR_ITEM_TYPE::TOOL );
    BOOST_CHECK_EQUAL( items[0].m_ActionName, ACTIONS::selectAll.GetName() );
    BOOST_CHECK( items[1].m_Type == TOOLBAR_ITEM_TYPE::TB_GROUP );
    BOOST_CHECK_EQUAL( items[1].m_GroupItems.size(), 2u );
}

BOOST_AUTO_TEST_CASE( ShiftF5GoesToTheLastPanelUsedWhileItIsShown )
{
    const std::vector<wxString> shown = { wxS( "PropertiesManager" ), wxS( "Search" ), wxS( "LayersManager" ) };

    // The last panel used, when it is shown: the Search panel, not Properties
    BOOST_CHECK( EDA_DRAW_FRAME::PanelToFocus( wxS( "Search" ), wxS( "PropertiesManager" ), shown )
                 == wxS( "Search" ) );

    // Nothing used yet, or the last one is hidden: the preferred panel
    BOOST_CHECK( EDA_DRAW_FRAME::PanelToFocus( wxEmptyString, wxS( "PropertiesManager" ), shown )
                 == wxS( "PropertiesManager" ) );
    BOOST_CHECK( EDA_DRAW_FRAME::PanelToFocus( wxS( "NetInspector" ), wxS( "PropertiesManager" ), shown )
                 == wxS( "PropertiesManager" ) );

    // Neither is shown: the first panel that is
    BOOST_CHECK( EDA_DRAW_FRAME::PanelToFocus( wxS( "Search" ), wxS( "PropertiesManager" ), { wxS( "LayersManager" ) } )
                 == wxS( "LayersManager" ) );

    // No panel at all
    BOOST_CHECK( EDA_DRAW_FRAME::PanelToFocus( wxS( "Search" ), wxS( "PropertiesManager" ), {} ).IsEmpty() );
}


BOOST_AUTO_TEST_CASE( TheKeyThatLeavesAPanelIsRecognizedByItsHotKey )
{
    const int shiftF5 = static_cast<int>( MD_SHIFT ) + static_cast<int>( WXK_F5 );

    BOOST_CHECK( EDA_DRAW_FRAME::IsHotKeyPress( shiftF5, WXK_F5, true, false, false ) );

    // Another modifier, none, or another key is not it
    BOOST_CHECK( !EDA_DRAW_FRAME::IsHotKeyPress( shiftF5, WXK_F5, false, false, false ) );
    BOOST_CHECK( !EDA_DRAW_FRAME::IsHotKeyPress( shiftF5, WXK_F5, true, true, false ) );
    BOOST_CHECK( !EDA_DRAW_FRAME::IsHotKeyPress( shiftF5, WXK_F4, true, false, false ) );

    // An action with no key is never pressed, whatever is typed
    BOOST_CHECK( !EDA_DRAW_FRAME::IsHotKeyPress( 0, 0, false, false, false ) );
}

BOOST_AUTO_TEST_SUITE_END()

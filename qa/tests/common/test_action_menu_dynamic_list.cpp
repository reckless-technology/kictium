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
#include <vector>

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <tool/action_menu.h>

// ACTION_MENU::SetDynamicList, the list of check entries a menu builds as it opens (the symbol editor's Tools > Mode
// list of modes, #303): the list is built when the menu holding it is opened, before the menu it is in is shown.

namespace
{
constexpr int FIRST_ID = 20000;

int listedCount( wxMenu& aMenu )
{
    int count = 0;

    for( int id = FIRST_ID; id < FIRST_ID + 10; ++id )
        count += aMenu.FindChildItem( id ) ? 1 : 0;

    return count;
}
} // namespace


BOOST_AUTO_TEST_SUITE( ActionMenuDynamicList )


BOOST_AUTO_TEST_CASE( OpeningTheParentBuildsTheSubmenusList )
{
    // A menu needs a display on GTK: without one the first wxMenu ends the process
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    std::vector<wxString> names = { wxS( "Normal" ) };
    int                   checked = 0;

    ACTION_MENU* tools = new ACTION_MENU( false );
    ACTION_MENU* mode = new ACTION_MENU( false );
    mode->SetTitle( wxS( "Mode" ) );
    mode->Append( wxID_HIGHEST + 1, wxS( "Add" ) );

    mode->SetDynamicList(
            FIRST_ID, 10,
            [&]( TOOL_MANAGER* )
            {
                std::vector<ACTION_MENU::DYNAMIC_LIST_ENTRY> entries;

                for( size_t ii = 0; ii < names.size(); ++ii )
                    entries.push_back( { names[ii], static_cast<int>( ii ) == checked } );

                return entries;
            },
            []( int )
            {
                return OPT_TOOL_EVENT();
            } );

    tools->Add( mode );
    BOOST_CHECK_EQUAL( listedCount( *mode ), 1 );

    // A second mode: opening Tools, before Mode is shown, lists it
    names.push_back( wxS( "Mode 1" ) );
    checked = 1;

    wxMenuEvent open( wxEVT_MENU_OPEN, 0, tools );
    tools->OnMenuEvent( open );

    BOOST_CHECK_EQUAL( listedCount( *mode ), 2 );
    BOOST_CHECK( mode->FindChildItem( FIRST_ID + 1 )->IsChecked() );
    BOOST_CHECK( !mode->FindChildItem( FIRST_ID )->IsChecked() );

    // The entries kept when the names are as shown: the same items, only the check moved
    wxMenuItem* first = mode->FindChildItem( FIRST_ID );
    checked = 0;
    tools->OnMenuEvent( open );

    BOOST_CHECK( mode->FindChildItem( FIRST_ID ) == first );
    BOOST_CHECK( first->IsChecked() );

    // The menu's own entries stay ahead of the list
    BOOST_CHECK_EQUAL( mode->FindItemByPosition( 0 )->GetId(), wxID_HIGHEST + 1 );

    delete tools;
}


BOOST_AUTO_TEST_SUITE_END()

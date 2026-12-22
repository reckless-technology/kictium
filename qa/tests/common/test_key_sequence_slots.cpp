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

// A key sequence that ends on a slot of the menu bar (#975): what the frame put there is chosen as a click chooses it.
// The frame is never shown and no menu is popped up, so nothing here waits for a user.

#include <qa_utils/wx_utils/unit_test_utils.h>

#include <bitmaps.h>
#include <key_sequence.h>
#include <menu_def.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/key_sequence_controller.h>
#include <tool/tool_event.h>
#include <tool/tool_manager.h>
#include <tool/tools_holder.h>
#include <widgets/wx_menubar.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <wx/app.h>
#include <wx/frame.h>


namespace
{
constexpr int ID_LOCAL_FILE = 20001;
constexpr int ID_LANGUAGE = 20002;
constexpr int ID_NEXT_TAB = 20003;
constexpr int ID_PREVIOUS_TAB = 20004;
constexpr int ID_DISABLED = 20005;


/// The File menu with a slot of each kind
MENU_DEF slotTree()
{
    using M = MENU_DEF;

    return M::Submenu(
            wxEmptyString,
            { M::Submenu(
                    'F', wxS( "&File" ),
                    { M::Item( 'U', wxS( "&Undo" ), ACTIONS::undo ), M::Slot( 'E', wxS( "Edit Local File" ), "file" ),
                      M::Slot( 'L', wxS( "Language" ), "languages" ), M::Slot( 'K', wxS( "Document Tabs" ), "tabs" ),
                      M::Slot( 'D', wxS( "Disabled" ), "disabled" ), M::Slot( 'N', wxS( "Nothing" ), "empty" ),
                      M::Slot( 'Q', wxS( "Quit" ), "quit" ) } ) } );
}


bool fillSlot( const std::string& aSlot, const MENU_DEF& aNode, ACTION_MENU& aParent )
{
    const BITMAPS none = BITMAPS::INVALID_BITMAP;

    if( aSlot == "file" )
    {
        aParent.Add( wxS( "Edit Local File..." ), wxEmptyString, ID_LOCAL_FILE, none );
    }
    else if( aSlot == "languages" )
    {
        ACTION_MENU* languages = new ACTION_MENU( false );
        languages->SetTitle( wxS( "Set Language" ) );
        languages->Add( wxS( "English" ), wxEmptyString, ID_LANGUAGE, none );
        aParent.Add( languages );
    }
    else if( aSlot == "tabs" )
    {
        aParent.Add( wxS( "Next Tab" ), wxEmptyString, ID_NEXT_TAB, none );
        aParent.AppendSeparator();
        aParent.Add( wxS( "Previous Tab" ), wxEmptyString, ID_PREVIOUS_TAB, none );
    }
    else if( aSlot == "disabled" )
    {
        aParent.Add( aNode.m_label, wxEmptyString, ID_DISABLED, none );
    }
    else if( aSlot == "quit" )
    {
        aParent.Add( wxS( "Close\tCtrl+W" ), wxEmptyString, wxID_CLOSE, none );
    }

    return true;
}


/// A frame whose menu bar is the tree above, and which notes the commands that reach it
class SLOT_FRAME : public wxFrame, public TOOLS_HOLDER
{
public:
    SLOT_FRAME() :
            wxFrame( nullptr, wxID_ANY, wxS( "Key sequence slots" ) )
    {
        SetMenuBar( BuildMenuBar( slotTree(), nullptr, fillSlot ) );

        Bind( wxEVT_MENU,
              [this]( wxCommandEvent& aEvent )
              {
                  m_commands.push_back( aEvent.GetId() );

                  if( aEvent.GetId() == wxID_CLOSE && m_onClose )
                      m_onClose();
              } );

        // Off until its menu is opened, as an item whose condition changed since the menu was last seen
        Bind(
                wxEVT_UPDATE_UI,
                [this]( wxUpdateUIEvent& aEvent )
                {
                    aEvent.Enable( m_isDisabledItemOn );
                },
                ID_DISABLED );
    }

    wxWindow* GetToolCanvas() const override { return nullptr; }

    bool GetKeySequenceSpec( KEY_SEQUENCE_SPEC& aSpec ) const override
    {
        aSpec.m_tree = std::make_shared<const MENU_DEF>( slotTree() );
        aSpec.m_roots = { { &ACTIONS::sequenceFile, 'F' } };
        return true;
    }

    std::vector<int>      m_commands;
    std::function<void()> m_onClose;
    bool                  m_isDisabledItemOn = false;
};


/// A controller that notes the menu it would show
class NOTING_CONTROLLER : public KEY_SEQUENCE_CONTROLLER
{
public:
    using KEY_SEQUENCE_CONTROLLER::KEY_SEQUENCE_CONTROLLER;

    std::vector<int> m_shownIds;
    int              m_shownCount = 0;

protected:
    void popUpMenu( ACTION_MENU& aMenu ) override
    {
        m_shownCount++;

        for( const wxMenuItem* item : aMenu.GetMenuItems() )
            m_shownIds.push_back( item->GetId() );
    }
};


/// The frame, its tool manager and its controller. Under GTK the test program has no display until one is opened.
struct SLOT_FIXTURE
{
    SLOT_FIXTURE()
    {
        if( !m_display.IsAvailable() )
            return;

        m_app = std::make_unique<KI_TEST::WINDOW_APP_FIXTURE>();
        m_frame = new SLOT_FRAME;
        m_manager = std::make_unique<TOOL_MANAGER>();
        m_manager->SetEnvironment( nullptr, nullptr, nullptr, nullptr, m_frame );
        m_controller = std::make_unique<NOTING_CONTROLLER>( m_manager.get() );
    }

    ~SLOT_FIXTURE()
    {
        m_controller.reset();
        m_manager.reset();

        if( m_frame )
            m_frame->Destroy();
    }

    /// Whether there is a display to make a window on; a test without one has nothing to check
    bool IsReady() const
    {
        if( !m_frame )
            BOOST_TEST_MESSAGE( "no display: skipped" );

        return m_frame != nullptr;
    }

    /// Type F and \a aKey, up to the choice that waits for the key's dispatch to end
    void TypeUpToTheChoice( int aKey )
    {
        BOOST_REQUIRE( m_controller->Begin( ACTIONS::sequenceFile ) );
        BOOST_CHECK( m_controller->Handle( TOOL_EVENT( TC_KEYBOARD, TA_KEY_PRESSED, aKey ) ) );
        BOOST_CHECK( !m_controller->IsPending() );
    }

    void Type( int aKey )
    {
        TypeUpToTheChoice( aKey );
        wxTheApp->ProcessPendingEvents();
    }

    KI_TEST::DISPLAY_FOR_WIDGETS                 m_display;
    std::unique_ptr<KI_TEST::WINDOW_APP_FIXTURE> m_app;
    SLOT_FRAME*                                  m_frame = nullptr;
    std::unique_ptr<TOOL_MANAGER>                m_manager;
    std::unique_ptr<NOTING_CONTROLLER>           m_controller;
};
} // namespace


BOOST_FIXTURE_TEST_SUITE( KeySequenceSlots, SLOT_FIXTURE )


BOOST_AUTO_TEST_CASE( ASlotWithOneItemRunsItOnceAfterTheKeysDispatch )
{
    if( !IsReady() )
        return;

    TypeUpToTheChoice( 'E' );
    BOOST_CHECK_MESSAGE( m_frame->m_commands.empty(), "the item ran inside the key's own dispatch" );

    wxTheApp->ProcessPendingEvents();

    BOOST_REQUIRE_EQUAL( m_frame->m_commands.size(), 1u );
    BOOST_CHECK_EQUAL( m_frame->m_commands[0], ID_LOCAL_FILE );
    BOOST_CHECK_EQUAL( m_controller->m_shownCount, 0 );
}


BOOST_AUTO_TEST_CASE( ASlotWithASubmenuShowsIt )
{
    if( !IsReady() )
        return;

    Type( 'L' );

    BOOST_CHECK( m_frame->m_commands.empty() );
    BOOST_REQUIRE_EQUAL( m_controller->m_shownCount, 1 );
    BOOST_REQUIRE_EQUAL( m_controller->m_shownIds.size(), 1u );
    BOOST_CHECK_EQUAL( m_controller->m_shownIds[0], ID_LANGUAGE );
}


BOOST_AUTO_TEST_CASE( ASlotWithSeveralItemsShowsThemWithoutTheirSeparator )
{
    if( !IsReady() )
        return;

    Type( 'K' );

    BOOST_CHECK( m_frame->m_commands.empty() );
    BOOST_REQUIRE_EQUAL( m_controller->m_shownCount, 1 );
    BOOST_REQUIRE_EQUAL( m_controller->m_shownIds.size(), 2u );
    BOOST_CHECK_EQUAL( m_controller->m_shownIds[0], ID_NEXT_TAB );
    BOOST_CHECK_EQUAL( m_controller->m_shownIds[1], ID_PREVIOUS_TAB );
}


BOOST_AUTO_TEST_CASE( AnEmptySlotTakesItsKeyAndDoesNothing )
{
    if( !IsReady() )
        return;

    Type( 'N' );

    BOOST_CHECK( m_frame->m_commands.empty() );
    BOOST_CHECK_EQUAL( m_controller->m_shownCount, 0 );
}


BOOST_AUTO_TEST_CASE( AnItemsStateIsReadWhenItsKeyIsTyped )
{
    if( !IsReady() )
        return;

    // The item was enabled when the menu was built; its condition says no now, though no menu was opened since
    Type( 'D' );
    BOOST_CHECK( m_frame->m_commands.empty() );

    m_frame->m_isDisabledItemOn = true;
    Type( 'D' );
    BOOST_REQUIRE_EQUAL( m_frame->m_commands.size(), 1u );
    BOOST_CHECK_EQUAL( m_frame->m_commands[0], ID_DISABLED );
}


BOOST_AUTO_TEST_CASE( AFrameMayGoAwayWhenItsCloseIsTyped )
{
    if( !IsReady() )
        return;

    bool isClosed = false;

    m_frame->m_onClose = [&]()
    {
        // What closing a frame does: its tools and the controller go, while the controller's own call is still running
        m_controller.reset();
        m_manager.reset();
        m_frame->Destroy();
        m_frame = nullptr;
        isClosed = true;
    };

    Type( 'Q' );
    BOOST_CHECK( isClosed );
}


BOOST_AUTO_TEST_CASE( TheBarMarksASlotsOneItemWithTheSlotsKey )
{
    if( !IsReady() )
        return;

    auto labelOf = [&]( const char* aSlot )
    {
        std::vector<wxMenuItem*> items = FindSlotItems( *m_frame->GetMenuBar(), aSlot );
        BOOST_REQUIRE_EQUAL( items.size(), 1u );
        return items[0]->GetItemLabel().BeforeFirst( '\t' );
    };

    BOOST_CHECK_EQUAL( labelOf( "file" ), wxS( "&Edit Local File..." ) );
    BOOST_CHECK_EQUAL( labelOf( "languages" ), wxS( "Set &Language" ) );

    // An editor under the project manager shows Close where the tree says Quit: the key stays Q, apart from the word
    BOOST_CHECK_EQUAL( labelOf( "quit" ), wxS( "Close (&Q)" ) );

    BOOST_CHECK_EQUAL( FindSlotItems( *m_frame->GetMenuBar(), "tabs" ).size(), 2u );
    BOOST_CHECK( FindSlotItems( *m_frame->GetMenuBar(), "empty" ).empty() );
    BOOST_CHECK( FindSlotItems( *m_frame->GetMenuBar(), "no such slot" ).empty() );
}

BOOST_AUTO_TEST_SUITE_END()

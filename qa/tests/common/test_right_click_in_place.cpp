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

/**
 * @file
 * A right-click menu built from a menu tree disables an entry that does not apply to the selection in its place,
 * never hides it (#932): an item, a submenu, an entry inside a submenu, and a slot, which becomes a disabled item with
 * its title so that its submenu's update() never runs. The frame's update-UI handler asks KeepDisabledInPlace() and
 * keeps such an entry disabled; the event object of a submenu's own items is the submenu (wxMenuBase::UpdateUI).
 * KiCad's own conditional menus, which say nothing, still hide.
 */

#include <boost/test/unit_test.hpp>
#include <qa_utils/wx_utils/unit_test_utils.h>

#include <base_units.h>
#include <eda_base_frame.h>
#include <eda_item.h>
#include <frame_type.h>
#include <menu_def.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/conditional_menu.h>
#include <tool/selection.h>
#include <tool/selection_conditions.h>

#include <memory>
#include <string>

#include <wx/event.h>
#include <wx/menu.h>


namespace
{
/// Something to select
class IN_PLACE_TEST_ITEM : public EDA_ITEM
{
public:
    IN_PLACE_TEST_ITEM() :
            EDA_ITEM( NOT_USED )
    {
    }

    wxString  GetClass() const override { return wxT( "IN_PLACE_TEST_ITEM" ); }
    EDA_ITEM* Clone() const override { return new IN_PLACE_TEST_ITEM(); }
};


/// A slot's submenu, as a tool builds one, counting the updates that would read the selection
class UPDATE_COUNTING_MENU : public ACTION_MENU
{
public:
    explicit UPDATE_COUNTING_MENU( int* aUpdateCount ) :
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


const char* const SLOT_NAME = "test-slot";
const wxString    SLOT_TITLE = wxT( "Unfold" );


/// Cut always applies; Delete, Edit, More's Paste and the slot only with a selection
MENU_DEF testTree()
{
    using M = MENU_DEF;
    using S = SELECTION_CONDITIONS;

    M slot = M::Slot( SLOT_TITLE, SLOT_NAME );
    slot.m_appliesTo = S::NotEmpty;

    return M::Submenu( wxEmptyString,
                       { M::Item( wxT( "Cut" ), ACTIONS::cut ),
                         M::Item( wxT( "Delete" ), ACTIONS::doDelete, S::NotEmpty ), M::Separator(),
                         M::Submenu( wxT( "Edit" ), S::NotEmpty, { M::Item( wxT( "Copy" ), ACTIONS::copy ) } ),
                         M::Submenu( wxT( "More" ), { M::Item( wxT( "Paste" ), ACTIONS::paste, S::NotEmpty ),
                                                      M::Item( wxT( "Undo" ), ACTIONS::undo ) } ),
                         slot } );
}


struct IN_PLACE_FIXTURE
{
    IN_PLACE_FIXTURE() :
            m_updateCount( 0 ),
            m_slotMenu( &m_updateCount )
    {
        m_slotMenu.SetTitle( SLOT_TITLE );
        m_slotMenu.SetSlotName( SLOT_NAME );

        CONDITIONAL_SLOT_FILLER fillSlot = [this]( const MENU_DEF& aSlot ) -> ACTION_MENU*
        {
            return aSlot.m_slot == SLOT_NAME ? &m_slotMenu : nullptr;
        };

        m_menu.reset( BuildConditionalMenu( testTree(), nullptr, fillSlot ) );
        m_selection.Add( &m_item );
    }

    /// What showing the menu does: evaluate it for the selection, then update every submenu
    void show( const SELECTION& aSelection )
    {
        m_menu->Evaluate( aSelection );
        m_menu->UpdateAll();
    }

    wxMenuItem* itemAt( size_t aIndex ) const { return m_menu->FindItemByPosition( aIndex ); }

    ACTION_MANAGER                    m_actionManager{ nullptr }; ///< gives every action its id
    int                               m_updateCount;
    UPDATE_COUNTING_MENU              m_slotMenu;
    std::unique_ptr<CONDITIONAL_MENU> m_menu;
    IN_PLACE_TEST_ITEM                m_item;
    SELECTION                         m_selection;
    SELECTION                         m_nothing;
};


/// A window can be made: not under GTK, which the test program starts wx without (it skips there)
bool canRunDisplayTests( boost::unit_test::test_unit_id )
{
    return KI_TEST::CanDoDisplayTests();
}


/// The least frame whose update-UI handler can be asked: it has no canvas and is never shown
class IN_PLACE_TEST_FRAME : public EDA_BASE_FRAME
{
public:
    IN_PLACE_TEST_FRAME() :
            EDA_BASE_FRAME( nullptr, FRAME_PCB_EDITOR, wxT( "Right-click test" ), wxDefaultPosition, wxSize( 400, 300 ),
                            wxDEFAULT_FRAME_STYLE, wxT( "RightClickTestFrame" ), nullptr, unityScale )
    {
    }

    wxWindow* GetToolCanvas() const override { return nullptr; }
};
} // namespace


BOOST_AUTO_TEST_SUITE( RightClickDisabledInPlace )


BOOST_AUTO_TEST_CASE( AnEntryThatDoesNotApplyIsDisabledInItsPlace )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    IN_PLACE_FIXTURE fixture;
    fixture.show( fixture.m_nothing );

    // Cut, Delete, the separator, Edit, More and the slot: all there, in the tree's order
    BOOST_REQUIRE_EQUAL( fixture.m_menu->GetMenuItemCount(), 6u );

    BOOST_CHECK_EQUAL( fixture.itemAt( 0 )->GetId(), ACTIONS::cut.GetUIId() );
    BOOST_CHECK( fixture.itemAt( 0 )->IsEnabled() );

    BOOST_CHECK_EQUAL( fixture.itemAt( 1 )->GetId(), ACTIONS::doDelete.GetUIId() );
    BOOST_CHECK( !fixture.itemAt( 1 )->IsEnabled() );
    BOOST_CHECK( fixture.m_menu->IsDisabledInPlace( ACTIONS::doDelete.GetUIId() ) );
    BOOST_CHECK( !fixture.m_menu->IsDisabledInPlace( ACTIONS::cut.GetUIId() ) );

    BOOST_CHECK( fixture.itemAt( 2 )->IsSeparator() );

    BOOST_CHECK( fixture.itemAt( 3 )->IsSubMenu() );
    BOOST_CHECK_EQUAL( fixture.itemAt( 3 )->GetItemLabel(), wxT( "Edit" ) );
    BOOST_CHECK( !fixture.itemAt( 3 )->IsEnabled() );

    // An entry inside a submenu that opens
    BOOST_REQUIRE( fixture.itemAt( 4 )->IsSubMenu() );
    BOOST_CHECK( fixture.itemAt( 4 )->IsEnabled() );
    wxMenu* more = fixture.itemAt( 4 )->GetSubMenu();
    BOOST_REQUIRE_EQUAL( more->GetMenuItemCount(), 2u );
    BOOST_CHECK_EQUAL( more->FindItemByPosition( 0 )->GetId(), ACTIONS::paste.GetUIId() );
    BOOST_CHECK( !more->FindItemByPosition( 0 )->IsEnabled() );
    BOOST_CHECK( more->FindItemByPosition( 1 )->IsEnabled() );

    // The slot: its title in its place, disabled, with no submenu, and its submenu never updated
    BOOST_CHECK( !fixture.itemAt( 5 )->IsSubMenu() );
    BOOST_CHECK_EQUAL( fixture.itemAt( 5 )->GetItemLabel(), SLOT_TITLE );
    BOOST_CHECK( !fixture.itemAt( 5 )->IsEnabled() );
    BOOST_CHECK_EQUAL( fixture.m_updateCount, 0 );
}


BOOST_AUTO_TEST_CASE( WithASelectionEveryEntryIsEnabledInTheSamePlaces )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    IN_PLACE_FIXTURE fixture;
    fixture.show( fixture.m_nothing );
    fixture.show( fixture.m_selection );

    BOOST_REQUIRE_EQUAL( fixture.m_menu->GetMenuItemCount(), 6u );
    BOOST_CHECK( fixture.itemAt( 1 )->IsEnabled() );
    BOOST_CHECK( !fixture.m_menu->IsDisabledInPlace( ACTIONS::doDelete.GetUIId() ) );
    BOOST_CHECK( fixture.itemAt( 3 )->IsEnabled() );
    BOOST_CHECK( fixture.itemAt( 4 )->GetSubMenu()->FindItemByPosition( 0 )->IsEnabled() );

    // The slot is its submenu now, and that is updated
    BOOST_CHECK( fixture.itemAt( 5 )->IsSubMenu() );
    BOOST_CHECK( fixture.itemAt( 5 )->IsEnabled() );
    BOOST_CHECK_GT( fixture.m_updateCount, 0 );
}


// The update-UI event of an item names the menu whose item it is (wxMenuBase::UpdateUI sets `this`, and recurses into
// each submenu with the submenu as `this`): the rule is asked of that menu
BOOST_AUTO_TEST_CASE( TheUpdateUiRuleKeepsInPlaceEntriesDisabledAtEveryLevel )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    IN_PLACE_FIXTURE fixture;
    fixture.show( fixture.m_nothing );

    const CONDITIONAL_MENU* top = fixture.m_menu.get();
    const wxMenu*           more = fixture.itemAt( 4 )->GetSubMenu();

    BOOST_CHECK( KeepDisabledInPlace( top, ACTIONS::doDelete.GetUIId() ) );
    BOOST_CHECK( !KeepDisabledInPlace( top, ACTIONS::cut.GetUIId() ) );

    // The nested entry is kept by its own menu's event, not by the top level's
    BOOST_CHECK( KeepDisabledInPlace( more, ACTIONS::paste.GetUIId() ) );
    BOOST_CHECK( !KeepDisabledInPlace( top, ACTIONS::paste.GetUIId() ) );
    BOOST_CHECK( !KeepDisabledInPlace( more, ACTIONS::undo.GetUIId() ) );

    // Anything but a right-click menu that disabled the item: the action's own conditions decide
    ACTION_MENU plain( false );
    BOOST_CHECK( !KeepDisabledInPlace( &plain, ACTIONS::doDelete.GetUIId() ) );
    BOOST_CHECK( !KeepDisabledInPlace( nullptr, ACTIONS::doDelete.GetUIId() ) );

    // The menu a tool shows is a clone: it keeps the rule for its items
    std::unique_ptr<ACTION_MENU> shown( fixture.m_menu->Clone() );
    BOOST_CHECK( KeepDisabledInPlace( shown.get(), ACTIONS::doDelete.GetUIId() ) );

    // Once the entry applies, the rule lets it go
    fixture.show( fixture.m_selection );
    BOOST_CHECK( !KeepDisabledInPlace( top, ACTIONS::doDelete.GetUIId() ) );
    BOOST_CHECK( !KeepDisabledInPlace( fixture.itemAt( 4 )->GetSubMenu(), ACTIONS::paste.GetUIId() ) );
}


BOOST_AUTO_TEST_CASE( KiCadsOwnConditionalMenusStillHide )
{
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    ACTION_MANAGER actionManager( nullptr );

    CONDITIONAL_MENU menu( nullptr );
    menu.AddItem( ACTIONS::cut, SELECTION_CONDITIONS::ShowAlways );
    menu.AddItem( ACTIONS::doDelete, SELECTION_CONDITIONS::NotEmpty );

    SELECTION nothing;
    menu.Evaluate( nothing );

    BOOST_REQUIRE_EQUAL( menu.GetMenuItemCount(), 1u );
    BOOST_CHECK_EQUAL( menu.FindItemByPosition( 0 )->GetId(), ACTIONS::cut.GetUIId() );
    BOOST_CHECK( !menu.IsDisabledInPlace( ACTIONS::doDelete.GetUIId() ) );
}


// The frame's handler, which enables an action's entry by the action's registered conditions, leaves an entry the
// right-click menu disabled in place disabled. It needs a frame, so it runs on macOS and Windows only (it skips under
// GTK, which the test program starts without a display); the rule it asks is tested above on every platform.
BOOST_FIXTURE_TEST_CASE( TheFramesUpdateUiLeavesAnInPlaceEntryDisabled, KI_TEST::WINDOW_APP_FIXTURE,
                         *boost::unit_test::precondition( canRunDisplayTests ) )
{
    IN_PLACE_TEST_FRAME* frame = new IN_PLACE_TEST_FRAME();

    {
        IN_PLACE_FIXTURE fixture;
        fixture.show( fixture.m_nothing );

        ACTION_CONDITIONS alwaysEnabled; // the default enable condition is always true

        wxUpdateUIEvent deleteEvent( ACTIONS::doDelete.GetUIId() );
        deleteEvent.SetEventObject( fixture.m_menu.get() );
        EDA_BASE_FRAME::HandleUpdateUIEvent( deleteEvent, frame, alwaysEnabled );
        BOOST_CHECK( deleteEvent.GetSetEnabled() );
        BOOST_CHECK( !deleteEvent.GetEnabled() );

        wxUpdateUIEvent cutEvent( ACTIONS::cut.GetUIId() );
        cutEvent.SetEventObject( fixture.m_menu.get() );
        EDA_BASE_FRAME::HandleUpdateUIEvent( cutEvent, frame, alwaysEnabled );
        BOOST_CHECK( cutEvent.GetEnabled() );

        // From the menu bar, or any other menu, the same action is enabled by its conditions
        ACTION_MENU     plain( false );
        wxUpdateUIEvent barEvent( ACTIONS::doDelete.GetUIId() );
        barEvent.SetEventObject( &plain );
        EDA_BASE_FRAME::HandleUpdateUIEvent( barEvent, frame, alwaysEnabled );
        BOOST_CHECK( barEvent.GetEnabled() );
    }

    // Heap-allocated and released with Destroy(): deleting a top-level window with no event loop crashes. The
    // fixture's idle processing deletes it
    frame->Destroy();
}

BOOST_AUTO_TEST_SUITE_END()

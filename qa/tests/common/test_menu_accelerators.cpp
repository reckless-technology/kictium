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

#include <wx/defs.h>

#include <hotkeys_basic.h>
#include <menu_def.h>
#include <tool/action_manager.h>
#include <tool/action_menu.h>
#include <tool/actions.h>
#include <tool/tool_event.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>

#include <memory>
#include <tuple>
#include <vector>

// The menu items of the key sequences: which keys stay native accelerators on macOS, and the label of one that is
// shown as text.

BOOST_AUTO_TEST_SUITE( MenuAccelerators )

BOOST_AUTO_TEST_CASE( ABareKeyIsNotANativeMenuAcceleratorOnMacOS )
{
    const int shiftR = MD_SHIFT + 'R';

    for( int bareKey :
         { static_cast<int>( '3' ), static_cast<int>( '2' ), static_cast<int>( ',' ), static_cast<int>( '+' ),
           static_cast<int>( WXK_NUMPAD_ADD ), shiftR, static_cast<int>( WXK_TAB ) } )
    {
        // Only macOS keeps a bare key from the menu's key equivalents
        BOOST_CHECK( !IsNativeMenuAccelerator( bareKey, true ) );
        BOOST_CHECK( IsNativeMenuAccelerator( bareKey, false ) );
    }

    // A key with Cmd (MD_CTRL), Option (MD_ALT) or another modifier beside it is not typed mid-command, and is native
    for( int key : { MD_CTRL + 'L', MD_ALT + 'W', MD_CTRL + MD_SHIFT + 'G', MD_SUPER + 'A' } )
        BOOST_CHECK( IsNativeMenuAccelerator( key, true ) );

    // No key at all is no accelerator to keep
    BOOST_CHECK( !IsNativeMenuAccelerator( 0, true ) );
}


BOOST_AUTO_TEST_CASE( AKeyShownAsTextFollowsTheLabelAndReplacesAnAccelerator )
{
    BOOST_CHECK_EQUAL( MenuLabelWithKeyText( wxS( "3D Viewer" ), wxS( "3" ) ), wxString( wxS( "3D Viewer (3)" ) ) );

    // The accelerator part of a label is dropped, so the key can never act as a key equivalent
    BOOST_CHECK_EQUAL( MenuLabelWithKeyText( wxS( "&3D Viewer\tAlt+3" ), wxS( "3" ) ),
                       wxString( wxS( "&3D Viewer (3)" ) ) );

    // A removed key leaves the plain label
    BOOST_CHECK_EQUAL( MenuLabelWithKeyText( wxS( "3D Viewer" ), wxString() ), wxString( wxS( "3D Viewer" ) ) );
}

BOOST_AUTO_TEST_CASE( APageKeyIsSpelledOutInAMenuLabel )
{
    BOOST_CHECK_EQUAL( MenuKeyText( WXK_PAGEUP ), wxString( _( "Page Up" ) ) );
    BOOST_CHECK_EQUAL( MenuKeyText( WXK_PAGEDOWN ), wxString( _( "Page Down" ) ) );

    // A modifier keeps its name before the key
    const wxString shiftPageUp = MenuKeyText( MD_SHIFT + static_cast<int>( WXK_PAGEUP ) );
    BOOST_CHECK( shiftPageUp.EndsWith( wxS( "+" ) + _( "Page Up" ) ) );
    BOOST_CHECK( shiftPageUp.StartsWith(
            KeyNameFromKeyCode( MD_SHIFT + static_cast<int>( WXK_PAGEUP ) ).BeforeLast( '+' ) ) );

    // Every other name is the hotkey file's
    for( int key : { static_cast<int>( WXK_END ), static_cast<int>( WXK_HOME ), static_cast<int>( '3' ) } )
        BOOST_CHECK_EQUAL( MenuKeyText( key ), KeyNameFromKeyCode( key ) );
}

BOOST_AUTO_TEST_SUITE_END()


namespace
{
/// A tool for the menus to belong to: a menu reads its items' keys through its tool's manager
class MENU_KEYS_TOOL : public TOOL_INTERACTIVE
{
public:
    MENU_KEYS_TOOL() :
            TOOL_INTERACTIVE( "test.MenuKeys" )
    {
    }

    void Reset( RESET_REASON ) override {}

private:
    void setTransitions() override {}
};


/// The keys of the two zoom pairs for one test, put back as they were afterwards
class ZOOM_KEYS
{
public:
    ZOOM_KEYS( int aZoomIn, int aZoomOut ) :
            m_saved{ { &ACTIONS::zoomIn, ACTIONS::zoomIn.GetHotKey() },
                     { &ACTIONS::zoomOut, ACTIONS::zoomOut.GetHotKey() },
                     { &ACTIONS::zoomInCenter, ACTIONS::zoomInCenter.GetHotKey() },
                     { &ACTIONS::zoomOutCenter, ACTIONS::zoomOutCenter.GetHotKey() } }
    {
        ACTIONS::zoomIn.SetHotKey( aZoomIn );
        ACTIONS::zoomOut.SetHotKey( aZoomOut );
        ACTIONS::zoomInCenter.SetHotKey( 0 );
        ACTIONS::zoomOutCenter.SetHotKey( 0 );
    }

    ~ZOOM_KEYS()
    {
        for( const auto& [action, key] : m_saved )
            action->SetHotKey( key );
    }

private:
    std::vector<std::pair<TOOL_ACTION*, int>> m_saved;
};


struct ZOOM_ITEMS
{
    wxString m_zoomIn;
    wxString m_zoomOut;
    bool     m_hasAccelerator;
};


/// The View menu's two zoom items as the PCB editor's menu tree defines them, built for a tool and given its keys
ZOOM_ITEMS buildZoomItems()
{
    TOOL_MANAGER    toolManager;
    MENU_KEYS_TOOL* tool = new MENU_KEYS_TOOL();

    toolManager.RegisterTool( tool );
    toolManager.GetActionManager()->UpdateHotKeys( false );

    using M = MENU_DEF;

    const MENU_DEF view =
            M::Submenu( 'V', _( "&View" ),
                        { M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomInCenter ).ByKey( ACTIONS::zoomIn ),
                          M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOutCenter ).ByKey( ACTIONS::zoomOut ) } );

    std::unique_ptr<ACTION_MENU> menu( BuildActionMenu( view, tool ) );
    menu->UpdateAll();

    wxMenuItem* zoomIn = menu->FindItem( ACTIONS::zoomInCenter.GetUIId() );
    wxMenuItem* zoomOut = menu->FindItem( ACTIONS::zoomOutCenter.GetUIId() );
    BOOST_REQUIRE( zoomIn && zoomOut );

    std::unique_ptr<wxAcceleratorEntry> zoomInAccelerator( zoomIn->GetAccel() );
    std::unique_ptr<wxAcceleratorEntry> zoomOutAccelerator( zoomOut->GetAccel() );

    return { zoomIn->GetItemLabel(), zoomOut->GetItemLabel(), zoomInAccelerator || zoomOutAccelerator };
}
} // namespace


// View > Zoom In and Zoom Out run zoomInCenter and zoomOutCenter and stand for zoomIn and zoomOut, whose keys the
// profile binds (#188). The menu is built hidden, as the PCB editor's tree defines the two items.
BOOST_AUTO_TEST_SUITE( MenuKeysOfAnotherAction )

BOOST_AUTO_TEST_CASE( UnderTheProfileTheZoomItemsShowThePageKeys )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // default.hotkeys binds common.Control.zoomIn and zoomOut to PgUp and PgDn
    ZOOM_KEYS        keys( WXK_PAGEUP, WXK_PAGEDOWN );
    const ZOOM_ITEMS items = buildZoomItems();

#ifdef __WXMAC__
    // A bare key is text on macOS, and the item shows the key of the action it stands for
    BOOST_CHECK_EQUAL( items.m_zoomIn, _( "Zoom &In" ) + wxS( " (" ) + _( "Page Up" ) + wxS( ")" ) );
    BOOST_CHECK_EQUAL( items.m_zoomOut, _( "Zoom &Out" ) + wxS( " (" ) + _( "Page Down" ) + wxS( ")" ) );
#else
    // Elsewhere the key would be the item's native accelerator, which would run the item's own action instead
    BOOST_CHECK_EQUAL( items.m_zoomIn, _( "Zoom &In" ) );
    BOOST_CHECK_EQUAL( items.m_zoomOut, _( "Zoom &Out" ) );
#endif

    BOOST_CHECK( !items.m_hasAccelerator );
}


BOOST_AUTO_TEST_CASE( AClearedMenuForgetsTheKeyActionOfAnItem )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    ZOOM_KEYS       keys( WXK_PAGEUP, WXK_PAGEDOWN );
    TOOL_MANAGER    toolManager;
    MENU_KEYS_TOOL* tool = new MENU_KEYS_TOOL();

    toolManager.RegisterTool( tool );
    toolManager.GetActionManager()->UpdateHotKeys( false );

    ACTION_MENU menu( false, tool );
    menu.Add( ACTIONS::zoomInCenter, false, _( "Zoom &In" ), &ACTIONS::zoomIn );
    menu.UpdateAll();

#ifdef __WXMAC__
    BOOST_CHECK_EQUAL( menu.FindItem( ACTIONS::zoomInCenter.GetUIId() )->GetItemLabel(),
                       _( "Zoom &In" ) + wxS( " (" ) + _( "Page Up" ) + wxS( ")" ) );
#endif

    // Rebuilt without a key action, as a menu is when the tree changes (a profile switch), the item shows its own key,
    // and zoomInCenter has none
    menu.Clear();
    menu.Add( ACTIONS::zoomInCenter, false, _( "Zoom &In" ) );
    menu.UpdateAll();

    wxMenuItem* zoomIn = menu.FindItem( ACTIONS::zoomInCenter.GetUIId() );
    BOOST_REQUIRE( zoomIn );
    BOOST_CHECK_EQUAL( zoomIn->GetItemLabel(), _( "Zoom &In" ) );

    std::unique_ptr<wxAcceleratorEntry> accelerator( zoomIn->GetAccel() );
    BOOST_CHECK( !accelerator );
}


BOOST_AUTO_TEST_CASE( InStockTheZoomItemsAreUnchanged )
{
    if( !KI_TEST::CanDoDisplayTests() )
        return;

    // The stock keys are native accelerators (a modifier on macOS, function keys elsewhere), and made the items' own
    // they would run zoomInCenter and zoomOutCenter, so the items keep no key, as before
#ifdef __WXMAC__
    ZOOM_KEYS keys( MD_CTRL + '+', MD_CTRL + '-' );
#else
    ZOOM_KEYS keys( WXK_F1, WXK_F2 );
#endif
    const ZOOM_ITEMS items = buildZoomItems();

    BOOST_CHECK_EQUAL( items.m_zoomIn, _( "Zoom &In" ) );
    BOOST_CHECK_EQUAL( items.m_zoomOut, _( "Zoom &Out" ) );
    BOOST_CHECK( !items.m_hasAccelerator );
}

BOOST_AUTO_TEST_SUITE_END()


// A menu is sized when it is first shown, and wxGTK sends its wxEVT_MENU_OPEN after that, so the keys beside its items
// are in place when the menu is built (#755): the first opening is as wide as the ones that follow.
BOOST_AUTO_TEST_SUITE( MenuKeysAtFirstOpening )

BOOST_AUTO_TEST_CASE( ABuiltMenuAndItsSubmenuAlreadyHoldTheirKeys )
{
    // A menu needs a display on GTK: without one the first wxMenu ends the process
    KI_TEST::DISPLAY_FOR_WIDGETS display;

    if( !display.IsAvailable() )
    {
        BOOST_TEST_MESSAGE( "Skipping test - no display available" );
        return;
    }

    // A native accelerator on each platform, which an item keeps for its own action
#ifdef __WXMAC__
    ZOOM_KEYS keys( MD_CTRL + '+', MD_CTRL + '-' );
#else
    ZOOM_KEYS keys( WXK_F1, WXK_F2 );
#endif

    TOOL_MANAGER    toolManager;
    MENU_KEYS_TOOL* tool = new MENU_KEYS_TOOL();

    toolManager.RegisterTool( tool );
    toolManager.GetActionManager()->UpdateHotKeys( false );

    using M = MENU_DEF;

    const MENU_DEF view =
            M::Submenu( 'V', _( "&View" ),
                        { M::Item( 'I', _( "Zoom &In" ), ACTIONS::zoomIn ),
                          M::Submenu( 'M', _( "&More" ), { M::Item( 'O', _( "Zoom &Out" ), ACTIONS::zoomOut ) } ) } );

    // No UpdateAll() and no wxEVT_MENU_OPEN: what the menu shows is what it was built with
    std::unique_ptr<ACTION_MENU> menu( BuildActionMenu( view, tool ) );

    wxMenuItem* zoomIn = menu->FindItem( ACTIONS::zoomIn.GetUIId() );
    wxMenuItem* zoomOut = menu->FindItem( ACTIONS::zoomOut.GetUIId() );
    BOOST_REQUIRE( zoomIn && zoomOut );

    std::unique_ptr<wxAcceleratorEntry> zoomInAccelerator( zoomIn->GetAccel() );
    std::unique_ptr<wxAcceleratorEntry> zoomOutAccelerator( zoomOut->GetAccel() );

    BOOST_CHECK( zoomInAccelerator );
    BOOST_CHECK( zoomOutAccelerator );
    BOOST_CHECK( zoomIn->GetItemLabel().Contains( wxS( "\t" ) ) );
    BOOST_CHECK( zoomOut->GetItemLabel().Contains( wxS( "\t" ) ) );
}

BOOST_AUTO_TEST_SUITE_END()


// With the keys of the menu items registered as native accelerators from the start (#755), Edit > Undo's Ctrl+Z reaches
// ACTION_MENU instead of the text editor that has the focus, which must undo its own text
BOOST_AUTO_TEST_SUITE( TextHistoryKeys )

BOOST_AUTO_TEST_CASE( UndoAndRedoAreTheTextEditorsOwn )
{
    BOOST_CHECK( TextHistoryKeyOf( 'Z', wxACCEL_CTRL ) == TEXT_HISTORY_KEY::UNDO );
    BOOST_CHECK( TextHistoryKeyOf( 'z', wxACCEL_CTRL ) == TEXT_HISTORY_KEY::UNDO );
    BOOST_CHECK( TextHistoryKeyOf( 'Y', wxACCEL_CTRL ) == TEXT_HISTORY_KEY::REDO );
    BOOST_CHECK( TextHistoryKeyOf( 'Z', wxACCEL_CTRL | wxACCEL_SHIFT ) == TEXT_HISTORY_KEY::REDO );
}

BOOST_AUTO_TEST_CASE( OtherKeysAreNotTextHistory )
{
    // The keys the text entries handle in TEXTENTRY_TRICKS, and a Z or Y without Ctrl or with Alt
    for( int key : { 'X', 'C', 'V', 'A', 'S' } )
        BOOST_CHECK( TextHistoryKeyOf( key, wxACCEL_CTRL ) == TEXT_HISTORY_KEY::NONE );

    BOOST_CHECK( TextHistoryKeyOf( 'Z', wxACCEL_NORMAL ) == TEXT_HISTORY_KEY::NONE );
    BOOST_CHECK( TextHistoryKeyOf( 'Z', wxACCEL_SHIFT ) == TEXT_HISTORY_KEY::NONE );
    BOOST_CHECK( TextHistoryKeyOf( 'Z', wxACCEL_CTRL | wxACCEL_ALT ) == TEXT_HISTORY_KEY::NONE );
    BOOST_CHECK( TextHistoryKeyOf( 'Y', wxACCEL_CTRL | wxACCEL_SHIFT ) == TEXT_HISTORY_KEY::NONE );
}

BOOST_AUTO_TEST_SUITE_END()

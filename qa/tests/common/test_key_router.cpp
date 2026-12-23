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
 * Where a key goes in an editor frame (#917): each row of KEY_ROUTER::Route()'s precedence, each kind of focused
 * control, and the key presses that Windows and macOS make up. No window is needed, so the routes that the UI suite
 * cannot reach, as it runs on Linux only, are pinned here.
 */

#include <boost/test/unit_test.hpp>

#include <ostream>
#include <string>

#include <wx/event.h>

#include <eda_draw_frame.h>
#include <key_router.h>
#include <tool/tool_event.h>

using TARGET = KEY_ROUTE::TARGET;


std::ostream& boost_test_print_type( std::ostream& aStream, const TARGET& aTarget )
{
    return aStream << "target " << static_cast<int>( aTarget );
}


namespace
{
const int PANEL_FOCUS_HOTKEY = static_cast<int>( MD_SHIFT ) + WXK_F5;


/// A key with the modifiers named in aModifiers: S(hift), C(trl), A(lt), M(eta) and P(hysical Control on macOS).
KEY_PRESS press( int aKeyCode, const std::string& aModifiers = "" )
{
    const auto isHeld = [&aModifiers]( char aModifier )
    {
        return aModifiers.find( aModifier ) != std::string::npos;
    };

    KEY_PRESS key;
    key.keyCode = aKeyCode;
    key.isShiftDown = isHeld( 'S' );
    key.isCtrlDown = isHeld( 'C' );
    key.isAltDown = isHeld( 'A' );
    key.isMetaDown = isHeld( 'M' );
    key.isPhysicalCtrlDown = isHeld( 'P' );
    return key;
}


FOCUS_FACTS inPanel( CONTROL_KEEPS aControlKeeps = CONTROL_KEEPS::NO_KEYS )
{
    FOCUS_FACTS focus;
    focus.panel = wxS( "Properties" );
    focus.controlKeeps = aControlKeeps;
    return focus;
}


FOCUS_FACTS inAppearancePanel()
{
    FOCUS_FACTS focus;
    focus.panel = wxS( "Appearance" );
    focus.isInAppearancePanel = true;
    return focus;
}


FOCUS_FACTS onCanvas()
{
    FOCUS_FACTS focus;
    focus.isOnShownCanvas = true;
    return focus;
}


/// The board editor with its canvas shown, a saved layer preset and a saved viewport.
FRAME_FACTS boardEditor()
{
    FRAME_FACTS frame;
    frame.hasDocumentTabs = true;
    frame.closeTabKey = CLOSE_TAB_KEY::CTRL_F4;
    frame.canSwitchLayerPresets = true;
    frame.canSwitchViewports = true;
    frame.panelFocusHotKey = PANEL_FOCUS_HOTKEY;
    frame.hasShownViewTools = true;
    frame.isDrawingCanvasShown = true;
    return frame;
}


FRAME_FACTS boardEditorOnMac()
{
    FRAME_FACTS frame = boardEditor();
    frame.isTabModifierPhysicalCtrl = true;
    frame.isViewportModifierAlt = true;
    return frame;
}


FRAME_FACTS symbolEditor()
{
    FRAME_FACTS frame = boardEditor();
    frame.closeTabKey = CLOSE_TAB_KEY::CTRL_W;
    frame.doListsPassLetters = true;
    frame.canSwitchLayerPresets = false;
    frame.canSwitchViewports = false;
    return frame;
}


FRAME_FACTS footprintEditor()
{
    FRAME_FACTS frame = boardEditor();
    frame.closeTabKey = CLOSE_TAB_KEY::CTRL_W;
    frame.doListsPassLetters = true;
    return frame;
}


TARGET targetOf( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus, const FRAME_FACTS& aFrame )
{
    return KEY_ROUTER::Route( aKey, aFocus, aFrame ).target;
}
} // namespace


BOOST_AUTO_TEST_SUITE( KeyRouter )


BOOST_AUTO_TEST_CASE( APanelsClaimComesFirst )
{
    const std::vector<KEY_CLAIM> claims = {
        { wxS( "Appearance" ),
          []( const KEY_PRESS&, const FOCUS_FACTS& )
          {
              return true;
          } },
        { wxS( "Properties" ),
          []( const KEY_PRESS& aKey, const FOCUS_FACTS& )
          {
              return aKey.keyCode == WXK_TAB && !aKey.isCtrlDown;
          } },
    };

    // Shift+Tab is the viewport switcher's key as well, and an open editor keeps every key
    for( const CONTROL_KEEPS keeps : { CONTROL_KEEPS::PROPERTY_GRID_KEYS, CONTROL_KEEPS::TYPED_TEXT } )
    {
        const KEY_ROUTE route = KEY_ROUTER::Route( press( WXK_TAB, "S" ), inPanel( keeps ), boardEditor(), claims );

        BOOST_TEST( route.target == TARGET::CLAIM );
        BOOST_TEST( route.claim == 1 );
    }

    // A key that the panel does not claim, and the claimed key with the focus elsewhere
    KEY_ROUTE route = KEY_ROUTER::Route( press( WXK_TAB, "C" ), inPanel(), boardEditor(), claims );
    BOOST_TEST( route.target == TARGET::NEXT_TAB );
    BOOST_TEST( route.claim == -1 );

    route = KEY_ROUTER::Route( press( WXK_TAB, "S" ), FOCUS_FACTS(), boardEditor(), claims );
    BOOST_TEST( route.target == TARGET::VIEWPORT_SWITCHER );
}


BOOST_AUTO_TEST_CASE( TheFirstClaimThatTakesTheKeyGetsIt )
{
    const auto takesEveryKey = []( const KEY_PRESS&, const FOCUS_FACTS& )
    {
        return true;
    };

    // A claim may depend on the control, as the library tree's arrow keys do
    const auto takesKeysOfAList = []( const KEY_PRESS&, const FOCUS_FACTS& aFocus )
    {
        return aFocus.controlKeeps == CONTROL_KEEPS::NAVIGATION;
    };

    const std::vector<KEY_CLAIM> claims = { { wxS( "Properties" ), takesKeysOfAList },
                                            { wxS( "Properties" ), takesEveryKey } };

    const FOCUS_FACTS onList = inPanel( CONTROL_KEEPS::NAVIGATION );

    BOOST_TEST( KEY_ROUTER::Route( press( WXK_LEFT ), onList, boardEditor(), claims ).claim == 0 );
    BOOST_TEST( KEY_ROUTER::Route( press( WXK_LEFT ), inPanel(), boardEditor(), claims ).claim == 1 );
}


BOOST_AUTO_TEST_CASE( CtrlBackquoteOpensThePresetSwitcherFromAnyFocus )
{
    for( const FOCUS_FACTS& focus : { onCanvas(), inAppearancePanel(), inPanel( CONTROL_KEEPS::TYPED_TEXT ) } )
        BOOST_TEST( targetOf( press( '`', "C" ), focus, boardEditor() ) == TARGET::LAYER_PRESET_SWITCHER );

    BOOST_TEST( targetOf( press( '`' ), inPanel(), boardEditor() ) == TARGET::NOT_ROUTED );
    BOOST_TEST( targetOf( press( '`', "A" ), inPanel(), boardEditor() ) == TARGET::NOT_ROUTED );
    BOOST_TEST( targetOf( press( '`', "CS" ), inPanel(), boardEditor() ) == TARGET::CANVAS_TOOLS );

    // With no switcher to open, it is a Ctrl chord like any other
    BOOST_TEST( targetOf( press( '`', "C" ), inPanel(), symbolEditor() ) == TARGET::CANVAS_TOOLS );
}


BOOST_AUTO_TEST_CASE( CtrlTabStepsTheTabsButNotInTheAppearancePanel )
{
    for( const FOCUS_FACTS& focus : { onCanvas(), FOCUS_FACTS(), inPanel( CONTROL_KEEPS::TYPED_TEXT ) } )
    {
        BOOST_TEST( targetOf( press( WXK_TAB, "C" ), focus, boardEditor() ) == TARGET::NEXT_TAB );
        BOOST_TEST( targetOf( press( WXK_TAB, "CS" ), focus, boardEditor() ) == TARGET::PREVIOUS_TAB );
    }

    BOOST_TEST( targetOf( press( WXK_TAB, "C" ), inAppearancePanel(), boardEditor() )
                == TARGET::LAYER_PRESET_SWITCHER );
    BOOST_TEST( targetOf( press( WXK_TAB, "CS" ), inAppearancePanel(), boardEditor() )
                == TARGET::LAYER_PRESET_SWITCHER );

    FRAME_FACTS withoutPresets = boardEditor();
    withoutPresets.canSwitchLayerPresets = false;
    BOOST_TEST( targetOf( press( WXK_TAB, "C" ), inAppearancePanel(), withoutPresets ) == TARGET::NOT_ROUTED );

    FRAME_FACTS withoutTabs = boardEditor();
    withoutTabs.hasDocumentTabs = false;
    BOOST_TEST( targetOf( press( WXK_TAB, "C" ), onCanvas(), withoutTabs ) == TARGET::LAYER_PRESET_SWITCHER );

    // Ctrl+Alt+Tab is not the tabs' key, nor a chord for the tools
    BOOST_TEST( targetOf( press( WXK_TAB, "CA" ), FOCUS_FACTS(), boardEditor() ) == TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( ShiftTabOpensTheViewportSwitcher )
{
    BOOST_TEST( targetOf( press( WXK_TAB, "S" ), onCanvas(), boardEditor() ) == TARGET::VIEWPORT_SWITCHER );
    BOOST_TEST( targetOf( press( WXK_TAB, "S" ), onCanvas(), symbolEditor() ) == TARGET::NOT_ROUTED );
    BOOST_TEST( targetOf( press( WXK_TAB ), onCanvas(), boardEditor() ) == TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( EachEditorHasItsOwnKeyToCloseATab )
{
    BOOST_TEST( targetOf( press( WXK_F4, "C" ), inAppearancePanel(), boardEditor() ) == TARGET::CLOSE_TAB );
    BOOST_TEST( targetOf( press( 'W', "C" ), inPanel(), boardEditor() ) == TARGET::CANVAS_TOOLS );

    BOOST_TEST( targetOf( press( 'W', "C" ), onCanvas(), symbolEditor() ) == TARGET::CLOSE_TAB );
    BOOST_TEST( targetOf( press( 0x17, "C" ), onCanvas(), symbolEditor() ) == TARGET::CLOSE_TAB );
    BOOST_TEST( targetOf( press( 'W', "CS" ), inPanel(), symbolEditor() ) == TARGET::CANVAS_TOOLS );
    BOOST_TEST( targetOf( press( 'W' ), inPanel(), symbolEditor() ) == TARGET::CANVAS_TOOLS );
    BOOST_TEST( targetOf( press( WXK_F4, "C" ), inPanel(), symbolEditor() ) == TARGET::SHOWN_VIEW_TOOLS );

    BOOST_TEST( targetOf( press( 'W', "C" ), inPanel( CONTROL_KEEPS::TYPED_TEXT ), footprintEditor() )
                == TARGET::CLOSE_TAB );
    BOOST_TEST( targetOf( press( 'W', "C" ), inAppearancePanel(), footprintEditor() ) == TARGET::CLOSE_TAB );

    // With no tab open the key closes no tab, and is left to File > Close
    for( FRAME_FACTS withoutTab : { symbolEditor(), footprintEditor() } )
    {
        withoutTab.closeTabKey = CLOSE_TAB_KEY::NO_KEY;
        BOOST_TEST( targetOf( press( 'W', "C" ), onCanvas(), withoutTab ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( 'W', "C" ), inPanel( CONTROL_KEEPS::NAVIGATION ), withoutTab )
                    == TARGET::CONTROL );
    }
}


BOOST_AUTO_TEST_CASE( ThePanelFocusKeyLeavesAPanelAheadOfItsControls )
{
    const KEY_PRESS key = press( WXK_F5, "S" );

    BOOST_TEST( targetOf( key, inPanel( CONTROL_KEEPS::TYPED_TEXT ), boardEditor() ) == TARGET::PANEL_FOCUS );
    BOOST_TEST( targetOf( key, onCanvas(), boardEditor() ) == TARGET::NOT_ROUTED );
    BOOST_TEST( targetOf( key, FOCUS_FACTS(), boardEditor() ) == TARGET::SHOWN_VIEW_TOOLS );

    FRAME_FACTS withoutHotKey = boardEditor();
    withoutHotKey.panelFocusHotKey = 0;
    BOOST_TEST( targetOf( key, inPanel(), withoutHotKey ) == TARGET::SHOWN_VIEW_TOOLS );
}


BOOST_AUTO_TEST_CASE( AFunctionKeyGoesToTheViewThatIsShown )
{
    // The 3D view in place of the canvas has tools of its own
    FRAME_FACTS with3DView = boardEditor();
    with3DView.isDrawingCanvasShown = false;

    BOOST_TEST( targetOf( press( WXK_F5 ), inPanel(), boardEditor() ) == TARGET::SHOWN_VIEW_TOOLS );
    BOOST_TEST( targetOf( press( WXK_F5 ), inPanel(), with3DView ) == TARGET::SHOWN_VIEW_TOOLS );
    BOOST_TEST( targetOf( press( WXK_F24 ), FOCUS_FACTS(), boardEditor() ) == TARGET::SHOWN_VIEW_TOOLS );
    BOOST_TEST( targetOf( press( WXK_F5 ), onCanvas(), boardEditor() ) == TARGET::NOT_ROUTED );

    FRAME_FACTS withoutTools = with3DView;
    withoutTools.hasShownViewTools = false;
    BOOST_TEST( targetOf( press( WXK_F5 ), inPanel(), withoutTools ) == TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( AChordOrAPlainCharacterGoesToTheCanvas )
{
    for( const FOCUS_FACTS& focus : { inPanel(), FOCUS_FACTS() } )
    {
        BOOST_TEST( targetOf( press( 'Z', "C" ), focus, boardEditor() ) == TARGET::CANVAS_TOOLS );
        BOOST_TEST( targetOf( press( 'Z', "CS" ), focus, boardEditor() ) == TARGET::CANVAS_TOOLS );
        BOOST_TEST( targetOf( press( 'E' ), focus, boardEditor() ) == TARGET::CANVAS_TOOLS );
        BOOST_TEST( targetOf( press( '0' ), focus, boardEditor() ) == TARGET::CANVAS_TOOLS );

        // Ctrl+Alt types a character on some keyboards, and the other keys keep their usual meaning
        BOOST_TEST( targetOf( press( 'E', "CA" ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( 'E', "S" ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( 'E', "A" ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( 'E', "M" ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( 'E', "P" ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( WXK_DELETE ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( WXK_LEFT ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
        BOOST_TEST( targetOf( press( WXK_TAB ), focus, boardEditor() ) == TARGET::NOT_ROUTED );
    }

    // The canvas's own handler takes them there, and they would act on a board that is not on screen here
    BOOST_TEST( targetOf( press( 'Z', "C" ), onCanvas(), boardEditor() ) == TARGET::NOT_ROUTED );

    FRAME_FACTS with3DView = boardEditor();
    with3DView.isDrawingCanvasShown = false;
    BOOST_TEST( targetOf( press( 'Z', "C" ), inPanel(), with3DView ) == TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( EachKindOfControlKeepsItsKeys )
{
    struct ROW
    {
        CONTROL_KEEPS keeps;
        TARGET        letter;
        TARGET        undo;        ///< Ctrl+Z
        TARGET        copy;        ///< Ctrl+C
        TARGET        functionKey; ///< F5
    };

    const std::vector<ROW> rows = {
        { CONTROL_KEEPS::NO_KEYS, TARGET::CANVAS_TOOLS, TARGET::CANVAS_TOOLS, TARGET::CANVAS_TOOLS,
          TARGET::SHOWN_VIEW_TOOLS },
        { CONTROL_KEEPS::TYPED_TEXT, TARGET::CONTROL, TARGET::CONTROL, TARGET::CONTROL, TARGET::CONTROL },
        { CONTROL_KEEPS::TEXT_TO_READ, TARGET::CONTROL, TARGET::CONTROL, TARGET::CONTROL, TARGET::SHOWN_VIEW_TOOLS },
        { CONTROL_KEEPS::NAVIGATION, TARGET::CONTROL, TARGET::CONTROL, TARGET::CONTROL, TARGET::SHOWN_VIEW_TOOLS },
        { CONTROL_KEEPS::LIST_KEYS, TARGET::CONTROL, TARGET::CONTROL, TARGET::CONTROL, TARGET::SHOWN_VIEW_TOOLS },
        { CONTROL_KEEPS::PROPERTY_GRID_KEYS, TARGET::CONTROL, TARGET::CANVAS_TOOLS, TARGET::CONTROL,
          TARGET::SHOWN_VIEW_TOOLS },
    };

    for( const ROW& row : rows )
    {
        BOOST_TEST_CONTEXT( "control " << static_cast<int>( row.keeps ) )
        {
            const FOCUS_FACTS focus = inPanel( row.keeps );

            BOOST_TEST( targetOf( press( 'E' ), focus, boardEditor() ) == row.letter );
            BOOST_TEST( targetOf( press( 'Z', "C" ), focus, boardEditor() ) == row.undo );
            BOOST_TEST( targetOf( press( 'C', "C" ), focus, boardEditor() ) == row.copy );
            BOOST_TEST( targetOf( press( WXK_F5 ), focus, boardEditor() ) == row.functionKey );
        }
    }
}


BOOST_AUTO_TEST_CASE( AListKeepsTheKeysThatMoveInIt )
{
    // The library lists of the footprint and symbol editors: these keys moved the canvas cursor, or deleted or canceled
    // on the canvas, before the editors asked the router (#917)
    for( const FRAME_FACTS& frame : { boardEditor(), footprintEditor(), symbolEditor() } )
    {
        for( int keyCode : { WXK_LEFT, WXK_RIGHT, WXK_UP, WXK_DOWN, WXK_DELETE, WXK_ESCAPE, WXK_RETURN } )
        {
            BOOST_TEST_CONTEXT( "key " << keyCode )
            {
                BOOST_TEST( targetOf( press( keyCode ), inPanel( CONTROL_KEEPS::LIST_KEYS ), frame )
                            == TARGET::CONTROL );
            }
        }
    }
}


// Jonny's decision of 2026-12-23 (#917): T Z starts from a library list, as it always has
BOOST_AUTO_TEST_CASE( AListPassesLettersOnlyInTheFootprintAndSymbolEditors )
{
    const FOCUS_FACTS inList = inPanel( CONTROL_KEEPS::LIST_KEYS );

    for( int keyCode : { 'T', 'Z', '0', '9' } )
    {
        BOOST_TEST_CONTEXT( "key " << keyCode )
        {
            BOOST_TEST( targetOf( press( keyCode ), inList, footprintEditor() ) == TARGET::CANVAS_TOOLS );
            BOOST_TEST( targetOf( press( keyCode ), inList, symbolEditor() ) == TARGET::CANVAS_TOOLS );
            BOOST_TEST( targetOf( press( keyCode ), inList, boardEditor() ) == TARGET::CONTROL );
        }
    }

    for( const FRAME_FACTS& frame : { footprintEditor(), symbolEditor() } )
    {
        // Only a plain one
        for( const char* modifiers : { "S", "C", "A", "M", "P" } )
            BOOST_TEST( targetOf( press( 'T', modifiers ), inList, frame ) == TARGET::CONTROL );

        // Only from a list: a choice, a text box and the property grid use the letters themselves
        for( CONTROL_KEEPS keeps : { CONTROL_KEEPS::NAVIGATION, CONTROL_KEEPS::TYPED_TEXT, CONTROL_KEEPS::TEXT_TO_READ,
                                     CONTROL_KEEPS::PROPERTY_GRID_KEYS } )
        {
            BOOST_TEST( targetOf( press( 'T' ), inPanel( keeps ), frame ) == TARGET::CONTROL );
        }
    }
}


BOOST_AUTO_TEST_CASE( OnMacTheTabKeysUseThePhysicalControlKey )
{
    const FRAME_FACTS frame = boardEditorOnMac();

    BOOST_TEST( targetOf( press( WXK_TAB, "P" ), onCanvas(), frame ) == TARGET::NEXT_TAB );
    BOOST_TEST( targetOf( press( WXK_TAB, "PS" ), onCanvas(), frame ) == TARGET::PREVIOUS_TAB );
    BOOST_TEST( targetOf( press( WXK_TAB, "P" ), inAppearancePanel(), frame ) == TARGET::LAYER_PRESET_SWITCHER );
    BOOST_TEST( targetOf( press( '`', "P" ), onCanvas(), frame ) == TARGET::LAYER_PRESET_SWITCHER );
    BOOST_TEST( targetOf( press( WXK_TAB, "A" ), onCanvas(), frame ) == TARGET::VIEWPORT_SWITCHER );
    BOOST_TEST( targetOf( press( WXK_TAB, "S" ), onCanvas(), frame ) == TARGET::NOT_ROUTED );

    // Command+` is the system's, and Command+F4 closes a tab
    BOOST_TEST( targetOf( press( '`', "C" ), onCanvas(), frame ) == TARGET::NOT_ROUTED );
    BOOST_TEST( targetOf( press( WXK_F4, "C" ), onCanvas(), frame ) == TARGET::CLOSE_TAB );
    BOOST_TEST( targetOf( press( WXK_F4, "P" ), onCanvas(), frame ) == TARGET::NOT_ROUTED );

    // Command+Tab is the system's as well
    BOOST_TEST( targetOf( press( WXK_TAB, "C" ), onCanvas(), frame ) == TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( AChordFromTheWindowsMenuBarTakesTheUsualRoute )
{
    // WM_MENUCHAR brings Ctrl+Z as its control character, with only the menu bar active
    const KEY_PRESS key = press( EDA_DRAW_FRAME::MenuBarChordKey( 0x1a, false, true, false ), "C" );

    BOOST_TEST( targetOf( key, FOCUS_FACTS(), boardEditor() ) == TARGET::CANVAS_TOOLS );
    BOOST_TEST( targetOf( key, inPanel( CONTROL_KEEPS::TYPED_TEXT ), boardEditor() ) == TARGET::CONTROL );
}


BOOST_AUTO_TEST_CASE( AKeyPressIsReadFromItsEvent )
{
    wxKeyEvent event( wxEVT_CHAR_HOOK );
    event.m_keyCode = 'Z';
    event.SetControlDown( true );
    event.SetShiftDown( true );

    KEY_PRESS key = KEY_PRESS::FromEvent( event );

    BOOST_TEST( key.keyCode == 'Z' );
    BOOST_TEST( key.isCtrlDown );
    BOOST_TEST( key.isShiftDown );
    BOOST_TEST( !key.isAltDown );
    BOOST_TEST( !key.isMetaDown );
    BOOST_TEST( !key.isPhysicalCtrlDown );

    event.SetControlDown( false );
    event.SetShiftDown( false );
    event.SetAltDown( true );
    event.SetRawControlDown( true );
    key = KEY_PRESS::FromEvent( event );

    BOOST_TEST( key.isAltDown );
    BOOST_TEST( !key.isShiftDown );

    // Only macOS tells the physical Control key from the shortcut modifier
#ifdef __WXMAC__
    BOOST_TEST( key.isPhysicalCtrlDown );
    BOOST_TEST( !key.isCtrlDown );
#else
    BOOST_TEST( !key.isPhysicalCtrlDown );
    BOOST_TEST( key.isCtrlDown );
#endif
}


BOOST_AUTO_TEST_SUITE_END()

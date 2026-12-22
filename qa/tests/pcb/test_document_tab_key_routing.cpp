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
 * Who owns Ctrl+Tab: the document tabs in a frame that has them, the layer-preset switcher only inside the Appearance
 * panel or in a frame without tabs. Pinned without a display, so no key state or window activation can change it.
 */

#include <boost/test/unit_test.hpp>

#include <document_tab_key_routing.h>
#include <key_router.h>
#include <wx/event.h>


BOOST_AUTO_TEST_SUITE( DocumentTabKeyRouting )


BOOST_AUTO_TEST_CASE( TabsOwnTheKeyOutsideTheAppearancePanel )
{
    BOOST_CHECK( DocumentTabsOwnTabKey( true, false ) );
}


BOOST_AUTO_TEST_CASE( AppearancePanelKeepsTheKeyWhileFocused )
{
    BOOST_CHECK( !DocumentTabsOwnTabKey( true, true ) );
}


BOOST_AUTO_TEST_CASE( FrameWithoutTabsNeverGivesTheKeyAway )
{
    BOOST_CHECK( !DocumentTabsOwnTabKey( false, false ) );
    BOOST_CHECK( !DocumentTabsOwnTabKey( false, true ) );
}


// The rule is written twice until the frames ask the router (#917), so the two must not drift apart
BOOST_AUTO_TEST_CASE( TheKeyRouterHasTheSameRule )
{
    wxKeyEvent event( wxEVT_CHAR_HOOK );
    event.m_keyCode = WXK_TAB;
    event.SetRawControlDown( true );
    BOOST_REQUIRE( IsDocumentTabModifier( event ) );

    for( const bool hasTabs : { false, true } )
    {
        for( const bool isInAppearancePanel : { false, true } )
        {
            FRAME_FACTS frame;
            frame.hasDocumentTabs = hasTabs;
            frame.canSwitchLayerPresets = true;
#ifdef __WXMAC__
            frame.isTabModifierPhysicalCtrl = true;
#endif

            FOCUS_FACTS focus;
            focus.isInAppearancePanel = isInAppearancePanel;

            const KEY_ROUTE::TARGET target = KEY_ROUTER::Route( KEY_PRESS::FromEvent( event ), focus, frame ).target;

            BOOST_CHECK_EQUAL( target == KEY_ROUTE::TARGET::NEXT_TAB,
                               DocumentTabsOwnTabKey( hasTabs, isInAppearancePanel ) );
            BOOST_CHECK_EQUAL( target == KEY_ROUTE::TARGET::LAYER_PRESET_SWITCHER,
                               !DocumentTabsOwnTabKey( hasTabs, isInAppearancePanel ) );
        }
    }
}


BOOST_AUTO_TEST_CASE( TabModifierIsControlAloneAndShiftReverses )
{
    wxKeyEvent event( wxEVT_CHAR_HOOK );
    event.m_keyCode = WXK_TAB;

#ifdef __WXMAC__
    event.m_rawControlDown = true;
#else
    event.m_controlDown = true;
#endif
    BOOST_CHECK( IsDocumentTabModifier( event ) );

    event.m_shiftDown = true;
    BOOST_CHECK( IsDocumentTabModifier( event ) );

    event.m_altDown = true;
    BOOST_CHECK( !IsDocumentTabModifier( event ) );
}


BOOST_AUTO_TEST_CASE( TabModifierNeedsControl )
{
    wxKeyEvent event( wxEVT_CHAR_HOOK );
    event.m_keyCode = WXK_TAB;
    BOOST_CHECK( !IsDocumentTabModifier( event ) );

    event.m_shiftDown = true;
    BOOST_CHECK( !IsDocumentTabModifier( event ) );
}


namespace
{
wxKeyEvent backquoteWith( bool aIsModifierDown, bool aIsShiftDown = false, bool aIsAltDown = false )
{
    wxKeyEvent event( wxEVT_CHAR_HOOK );
    event.m_keyCode = '`';

#ifdef __WXMAC__
    event.m_rawControlDown = aIsModifierDown;
#else
    event.m_controlDown = aIsModifierDown;
#endif
    event.m_shiftDown = aIsShiftDown;
    event.m_altDown = aIsAltDown;
    return event;
}
} // namespace


BOOST_AUTO_TEST_CASE( ControlBackquoteOpensTheLayerPresetSwitcher )
{
    BOOST_CHECK( IsLayerPresetSwitcherKey( backquoteWith( true ) ) );
}


BOOST_AUTO_TEST_CASE( PlainAndAltBackquoteStayNetHighlighting )
{
    BOOST_CHECK( !IsLayerPresetSwitcherKey( backquoteWith( false ) ) );
    BOOST_CHECK( !IsLayerPresetSwitcherKey( backquoteWith( false, false, true ) ) );
    BOOST_CHECK( !IsLayerPresetSwitcherKey( backquoteWith( true, false, true ) ) );
}


BOOST_AUTO_TEST_CASE( ControlShiftBackquoteIsNotTheSwitcherKey )
{
    BOOST_CHECK( !IsLayerPresetSwitcherKey( backquoteWith( true, true ) ) );
}


BOOST_AUTO_TEST_CASE( ControlTabIsNeverTheLayerPresetSwitcherKey )
{
    wxKeyEvent event = backquoteWith( true );
    event.m_keyCode = WXK_TAB;
    BOOST_CHECK( !IsLayerPresetSwitcherKey( event ) );
    BOOST_CHECK( IsDocumentTabModifier( event ) );
}


// The echo of the key that opened a view switcher (#497). On Windows a Ctrl+` tap's key-down was processed again after
// the switcher closed, as wxEVT_KEY_DOWN '`' and then wxEVT_CHAR '`' (Highlight Net), with no char hook of its own and
// not with the opener's timestamp; a real press is always raised first as a char hook.

using KIND = VIEW_SWITCHER_KEY_ECHO::KIND;


BOOST_AUTO_TEST_CASE( NothingIsAnEchoUntilASwitcherOpens )
{
    VIEW_SWITCHER_KEY_ECHO echo;

    BOOST_CHECK( !echo.IsEcho( KIND::KEY_DOWN, '`', false ) );
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR, '`', false ) );
}


BOOST_AUTO_TEST_CASE( TheOpeningKeysLateKeyDownAndCharacterAreTheEcho )
{
    VIEW_SWITCHER_KEY_ECHO echo;
    echo.Watch( '`' );

    BOOST_CHECK( echo.IsEcho( KIND::KEY_DOWN, '`', false ) );
    BOOST_CHECK( echo.IsWatching() ); // its character still follows
    BOOST_CHECK( echo.IsEcho( KIND::CHAR, '`', false ) );
    BOOST_CHECK( !echo.IsWatching() );
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR, '`', false ) ); // one echo only
}


BOOST_AUTO_TEST_CASE( TheTabSwitchersEchoIsDroppedToo )
{
    VIEW_SWITCHER_KEY_ECHO echo;
    echo.Watch( WXK_TAB );

    BOOST_CHECK( echo.IsEcho( KIND::KEY_DOWN, WXK_TAB, false ) );
    BOOST_CHECK( echo.IsEcho( KIND::CHAR, WXK_TAB, false ) );
}


BOOST_AUTO_TEST_CASE( ARealPressIsNeverTheEcho )
{
    VIEW_SWITCHER_KEY_ECHO echo;
    echo.Watch( '`' );

    // A plain ` right after the switcher closes, or a second Ctrl+`: its char hook comes first
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR_HOOK, '`', false ) );
    BOOST_CHECK( !echo.IsWatching() );
    BOOST_CHECK( !echo.IsEcho( KIND::KEY_DOWN, '`', false ) );
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR, '`', false ) );
}


BOOST_AUTO_TEST_CASE( AnotherKeyEndsTheWatch )
{
    VIEW_SWITCHER_KEY_ECHO echo;
    echo.Watch( '`' );

    BOOST_CHECK( !echo.IsEcho( KIND::KEY_DOWN, 'X', false ) );
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR, '`', false ) );

    echo.Watch( '`' );
    BOOST_CHECK( !echo.IsEcho( KIND::CHAR, 'x', false ) );
    BOOST_CHECK( !echo.IsWatching() );
}


BOOST_AUTO_TEST_CASE( AModifierAloneKeepsTheWatch )
{
    VIEW_SWITCHER_KEY_ECHO echo;
    echo.Watch( '`' );

    BOOST_CHECK( !echo.IsEcho( KIND::CHAR_HOOK, WXK_CONTROL, true ) ); // Ctrl's auto-repeat
    BOOST_CHECK( !echo.IsEcho( KIND::KEY_DOWN, WXK_CONTROL, true ) );
    BOOST_CHECK( echo.IsWatching() );
    BOOST_CHECK( echo.IsEcho( KIND::KEY_DOWN, '`', false ) );
}


BOOST_AUTO_TEST_SUITE_END()

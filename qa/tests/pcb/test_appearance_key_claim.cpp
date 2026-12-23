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
 * The keys the Appearance panel claims (#917, route E3). With the default keys no UI case can tell the claim from the
 * canvas's own actions, so the claim is pinned here.
 */

#include <boost/test/unit_test.hpp>

#include <hotkeys_basic.h>
#include <key_router.h>
#include <tool/tool_action.h>
#include <tools/pcb_actions.h>
#include <widgets/appearance_controls.h>


namespace
{
using FOCUS_KEY = APPEARANCE_CONTROLS::FOCUS_KEY;


/// Gives an action hotkeys for one test, and its own back after it
class SCOPED_HOTKEYS
{
public:
    SCOPED_HOTKEYS( TOOL_ACTION& aAction, int aHotKey, int aHotKeyAlt = 0 ) :
            m_action( aAction ),
            m_hotKey( aAction.GetHotKey() ),
            m_hotKeyAlt( aAction.GetHotKeyAlt() )
    {
        m_action.SetHotKey( aHotKey, aHotKeyAlt );
    }

    ~SCOPED_HOTKEYS() { m_action.SetHotKey( m_hotKey, m_hotKeyAlt ); }

private:
    TOOL_ACTION& m_action;
    int          m_hotKey;
    int          m_hotKeyAlt;
};


FOCUS_KEY focusKeyOf( const KEY_PRESS& aKey, CONTROL_KEEPS aControlKeeps = CONTROL_KEEPS::NO_KEYS )
{
    FOCUS_FACTS focus;
    focus.panel = wxS( "LayersManager" );
    focus.isInAppearancePanel = true;
    focus.controlKeeps = aControlKeeps;
    return APPEARANCE_CONTROLS::FocusKeyOf( aKey, focus );
}


const KEY_PRESS LETTER_L = { .keyCode = 'L' };
const KEY_PRESS SHIFT_L = { .keyCode = 'L', .isShiftDown = true };
const KEY_PRESS CTRL_D = { .keyCode = 'D', .isCtrlDown = true };
} // namespace


BOOST_AUTO_TEST_SUITE( AppearanceKeyClaim )


BOOST_AUTO_TEST_CASE( TheDefaultKeys )
{
    SCOPED_HOTKEYS layers( PCB_ACTIONS::showAppearanceLayers, 'L' );
    SCOPED_HOTKEYS objects( PCB_ACTIONS::showAppearanceObjects, static_cast<int>( MD_CTRL ) + 'D' );

    BOOST_CHECK( focusKeyOf( LETTER_L ) == FOCUS_KEY::RETURN_TO_CANVAS );
    BOOST_CHECK( focusKeyOf( CTRL_D ) == FOCUS_KEY::OBJECTS_TAB );

    BOOST_CHECK( focusKeyOf( SHIFT_L ) == FOCUS_KEY::NONE );
    BOOST_CHECK( focusKeyOf( { .keyCode = 'D' } ) == FOCUS_KEY::NONE );
}


/**
 * The frame does not send Shift+L to the canvas, so from the panel only the claim can act on it.
 */
BOOST_AUTO_TEST_CASE( AKeyTheFrameDoesNotRoute )
{
    SCOPED_HOTKEYS layers( PCB_ACTIONS::showAppearanceLayers, static_cast<int>( MD_SHIFT ) + 'L' );

    BOOST_CHECK( focusKeyOf( SHIFT_L ) == FOCUS_KEY::RETURN_TO_CANVAS );
    BOOST_CHECK( focusKeyOf( LETTER_L ) == FOCUS_KEY::NONE );

    FOCUS_FACTS focus;
    focus.panel = wxS( "LayersManager" );
    focus.isInAppearancePanel = true;

    FRAME_FACTS frame;
    frame.isDrawingCanvasShown = true;

    const std::vector<KEY_CLAIM> claims = { { focus.panel, []( const KEY_PRESS& aKey, const FOCUS_FACTS& aFocus )
                                              {
                                                  return APPEARANCE_CONTROLS::FocusKeyOf( aKey, aFocus )
                                                         != FOCUS_KEY::NONE;
                                              } } };

    BOOST_CHECK( KEY_ROUTER::Route( SHIFT_L, focus, frame, claims ).target == KEY_ROUTE::TARGET::CLAIM );
    BOOST_CHECK( KEY_ROUTER::Route( SHIFT_L, focus, frame ).target == KEY_ROUTE::TARGET::NOT_ROUTED );
}


BOOST_AUTO_TEST_CASE( AnUnboundActionTakesNoKey )
{
    SCOPED_HOTKEYS layers( PCB_ACTIONS::showAppearanceLayers, 0 );
    SCOPED_HOTKEYS objects( PCB_ACTIONS::showAppearanceObjects, 0 );

    for( const KEY_PRESS& key : { LETTER_L, CTRL_D, KEY_PRESS() } )
        BOOST_CHECK( focusKeyOf( key ) == FOCUS_KEY::NONE );
}


BOOST_AUTO_TEST_CASE( AControlThatUsesKeysKeepsThem )
{
    SCOPED_HOTKEYS layers( PCB_ACTIONS::showAppearanceLayers, 'L' );

    for( const CONTROL_KEEPS keeps : { CONTROL_KEEPS::TYPED_TEXT, CONTROL_KEEPS::TEXT_TO_READ,
                                       CONTROL_KEEPS::NAVIGATION, CONTROL_KEEPS::LIST_KEYS } )
    {
        BOOST_CHECK( focusKeyOf( LETTER_L, keeps ) == FOCUS_KEY::NONE );
    }
}


BOOST_AUTO_TEST_SUITE_END()

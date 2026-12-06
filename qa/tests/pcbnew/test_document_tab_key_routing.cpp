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


BOOST_AUTO_TEST_SUITE_END()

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

#include <eda_draw_frame.h>
#include <key_router.h>

// Which key the Windows menu loop received with only the menu bar active is a Ctrl chord for the tools (#480).

BOOST_AUTO_TEST_SUITE( MenuBarChord )

BOOST_AUTO_TEST_CASE( CtrlLettersAreTheirChords )
{
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 1, false, true, false ), 'A' );
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x1a, false, true, false ), 'Z' ); // Ctrl+Z
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x19, false, true, false ), 'Y' ); // Ctrl+Y
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x0d, false, true, false ), 'M' ); // Ctrl+M, not Enter
}


BOOST_AUTO_TEST_CASE( AMnemonicStaysWithTheMenu )
{
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 'e', false, false, false ), 0 );  // E, the bar's mnemonic
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 'e', false, false, true ), 0 );   // Alt+E
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x05, false, true, true ), 0 );   // Ctrl+Alt+E, AltGr
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x0d, false, false, false ), 0 ); // Enter
}


BOOST_AUTO_TEST_CASE( ADroppedDownMenuKeepsEveryKey )
{
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0x1a, true, true, false ), 0 );
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 'u', true, false, false ), 0 );
}


BOOST_AUTO_TEST_CASE( OnlyControlCharactersAreChords )
{
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 0, false, true, false ), 0 );
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 27, false, true, false ), 0 ); // Ctrl+[
    BOOST_CHECK_EQUAL( EDA_DRAW_FRAME::MenuBarChordKey( 'z', false, true, false ), 0 );
}


// The chord is sent on as a key press, which goes where the same chord typed with that focus goes (#917)
BOOST_AUTO_TEST_CASE( AChordGoesWhereATypedOneDoes )
{
    using TARGET = KEY_ROUTE::TARGET;

    struct ROW
    {
        const char*   name;
        CONTROL_KEEPS controlKeeps;
        TARGET        undo; ///< Ctrl+Z
        TARGET        copy; ///< Ctrl+C
    };

    const ROW rows[] = {
        { "nothing, or a button", CONTROL_KEEPS::NO_KEYS, TARGET::CANVAS_TOOLS, TARGET::CANVAS_TOOLS },
        { "a list", CONTROL_KEEPS::NAVIGATION, TARGET::CONTROL, TARGET::CONTROL },
        { "a text box", CONTROL_KEEPS::TYPED_TEXT, TARGET::CONTROL, TARGET::CONTROL },
        { "the property grid", CONTROL_KEEPS::PROPERTY_GRID_KEYS, TARGET::CANVAS_TOOLS, TARGET::CONTROL },
    };

    FRAME_FACTS frame;
    frame.hasDocumentTabs = true;
    frame.closeTabKey = CLOSE_TAB_KEY::CTRL_F4;
    frame.hasShownViewTools = true;
    frame.isDrawingCanvasShown = true;

    const auto targetOf = [&frame]( int aMenuChar, bool aIsShiftDown, CONTROL_KEEPS aControlKeeps )
    {
        const int        key = EDA_DRAW_FRAME::MenuBarChordKey( aMenuChar, false, true, false );
        const wxKeyEvent event = EDA_DRAW_FRAME::MenuBarChordEvent( key, aIsShiftDown );

        FOCUS_FACTS focus;
        focus.controlKeeps = aControlKeeps;

        return KEY_ROUTER::Route( KEY_PRESS::FromEvent( event ), focus, frame ).target;
    };

    for( const ROW& row : rows )
    {
        BOOST_TEST_CONTEXT( row.name )
        {
            BOOST_CHECK( targetOf( 0x1a, false, row.controlKeeps ) == row.undo );
            BOOST_CHECK( targetOf( 0x1a, true, row.controlKeeps ) == row.undo ); // Ctrl+Shift+Z
            BOOST_CHECK( targetOf( 0x03, false, row.controlKeeps ) == row.copy );
        }
    }
}


BOOST_AUTO_TEST_CASE( AChordEventCarriesItsKeyAndModifiers )
{
    const wxKeyEvent event = EDA_DRAW_FRAME::MenuBarChordEvent( 'Z', true );

    BOOST_CHECK( event.GetEventType() == wxEVT_CHAR_HOOK );
    BOOST_CHECK_EQUAL( event.GetKeyCode(), 'Z' );
    BOOST_CHECK( event.ControlDown() );
    BOOST_CHECK( event.ShiftDown() );
    BOOST_CHECK( !event.AltDown() );
}

BOOST_AUTO_TEST_SUITE_END()

/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <boost/test/unit_test.hpp>

#include <eda_draw_frame.h>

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

BOOST_AUTO_TEST_SUITE_END()

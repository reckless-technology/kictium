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

#include <wx/defs.h>

#include <hotkeys_basic.h>
#include <tool/tool_event.h>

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

BOOST_AUTO_TEST_SUITE_END()

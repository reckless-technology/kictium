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

#include <tools/drc_online_cancel_key.h>


BOOST_AUTO_TEST_SUITE( DrcOnlineCancelKey )


// Escape cancels on every platform
BOOST_AUTO_TEST_CASE( EscapeCancelsEverywhere )
{
    BOOST_CHECK( IsOnlineDrcCancelKey( WXK_ESCAPE, WXK_NONE, wxMOD_NONE, false ) );
    BOOST_CHECK( IsOnlineDrcCancelKey( WXK_ESCAPE, WXK_NONE, wxMOD_NONE, true ) );
}


// Command-period is wxMOD_CONTROL and a period on macOS (the Control key itself is wxMOD_RAW_CONTROL there)
BOOST_AUTO_TEST_CASE( CommandPeriodCancelsOnMacintoshOnly )
{
    BOOST_CHECK( IsOnlineDrcCancelKey( '.', '.', wxMOD_CONTROL, true ) );
    BOOST_CHECK( IsOnlineDrcCancelKey( '.', WXK_NONE, wxMOD_CONTROL, true ) );
    BOOST_CHECK( IsOnlineDrcCancelKey( WXK_NONE, '.', wxMOD_CONTROL, true ) );

    // Control-period elsewhere is not a cancel
    BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_CONTROL, false ) );
}


// A period alone, or with another modifier, and other keys with Command, are not a cancel
BOOST_AUTO_TEST_CASE( OtherKeysDoNotCancel )
{
    for( bool isMacintosh : { false, true } )
    {
        BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_NONE, isMacintosh ) );
        BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_SHIFT, isMacintosh ) );
        BOOST_CHECK( !IsOnlineDrcCancelKey( ',', ',', wxMOD_CONTROL, isMacintosh ) );
        BOOST_CHECK( !IsOnlineDrcCancelKey( 'C', 'C', wxMOD_CONTROL, isMacintosh ) );
        BOOST_CHECK( !IsOnlineDrcCancelKey( WXK_RETURN, WXK_NONE, wxMOD_NONE, isMacintosh ) );
    }

    BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_CONTROL | wxMOD_SHIFT, true ) );

#ifdef __WXMAC__
    // The Control key itself, which is not Command there
    BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_RAW_CONTROL, true ) );
#endif

    BOOST_CHECK( !IsOnlineDrcCancelKey( '.', '.', wxMOD_CONTROL | wxMOD_ALT, true ) );
}


BOOST_AUTO_TEST_SUITE_END()

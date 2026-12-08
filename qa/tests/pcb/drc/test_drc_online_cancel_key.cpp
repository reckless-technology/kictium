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


// The test covers the wx key path only.  On macOS Command-period never arrives there as a key event: AppKit makes it the
// cancel: action first, and it is caught by a native monitor (KIPLATFORM::UI::AddCommandPeriodMonitor()), which needs
// a real key press on a Mac to check.


// Escape cancels
BOOST_AUTO_TEST_CASE( EscapeCancels )
{
    BOOST_CHECK( IsOnlineDrcCancelKey( WXK_ESCAPE ) );
}


// A period is not a cancel on the wx path, with or without Control or Command, and nor are other keys
BOOST_AUTO_TEST_CASE( OtherKeysDoNotCancel )
{
    BOOST_CHECK( !IsOnlineDrcCancelKey( '.' ) );
    BOOST_CHECK( !IsOnlineDrcCancelKey( ',' ) );
    BOOST_CHECK( !IsOnlineDrcCancelKey( 'C' ) );
    BOOST_CHECK( !IsOnlineDrcCancelKey( WXK_RETURN ) );
    BOOST_CHECK( !IsOnlineDrcCancelKey( WXK_NONE ) );
}


BOOST_AUTO_TEST_SUITE_END()

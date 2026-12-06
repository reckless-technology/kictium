#!/usr/bin/env python3
# This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
# Copyright Reckless Technology.
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
#
# SPDX-License-Identifier: GPL-3.0-only
"""
Browse Violations (design section 5.7, piece C6): `Shift+V` with nothing running shows the Messages panel, and with
Route Single Track running it is still the via-size popup, which comes up at the pointer. `Esc` closes the popup and
ends the route. The panel is captured after the key.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The editor's status bar, where the running tool is named
STATUS_REGION = ( 0, 938, 1600, 62 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # The panel starts hidden: the key shows it
    before = session.capture( 'before', session.region( 'pcbnew_messages' ) )
    session.key( 'shift+v' )
    session.wait_for_change( session.region( 'pcbnew_messages' ), before )
    session.wait_idle( session.region( 'pcbnew_messages' ), interval = 1.0, equal_captures = 3 )
    session.check_picture( 'messages_shown', session.region( 'pcbnew_messages' ) )

    # With a route running, the key is the router's: a popup at the pointer lists the via sizes
    idle = session.capture( 'idle', STATUS_REGION )
    session.key( 'p', 't' )
    session.wait_for_change( STATUS_REGION, idle )

    windows_before = { window[0] for window in session.mapped_windows() }
    session.key( 'shift+v' )

    def popup_windows():
        return [ window for window in session.mapped_windows()
                 if window[0] not in windows_before and window[4] > 100 and window[5] > 20 ]

    popup = harness.wait_for( popup_windows, 10, 'the via size popup' )
    session.check( abs( popup[0][2] - session.pointer()[0] ) <= 4, 'the popup is not at the pointer: %r' % ( popup[0], ) )

    session.key( 'Escape' )
    harness.wait_for( lambda: not popup_windows(), 10, 'the popup to close' )
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle( STATUS_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'browse_violations' ) )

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
A command started while the Stackup tab is shown (#443, piece T3). The Stackup tab is open and active; Place > Track
(Interactive Routing) chosen from the menu shows the Board tab first and starts the router there, which the status bar's
tool field shows. The router is left, the Stackup tab is raised again, and Ctrl+Z there changes nothing on the board: the
board's tab has no modified mark before and after, and no undo of the nudge made earlier takes place.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

STATUS_REGION = ( 0, 938, 1600, 62 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    content = session.canvas_rectangle()
    strip_height = session.canvas_shift( 'pcbnew' )
    strip = ( content[ 0 ], content[ 1 ] - strip_height, 700, strip_height )
    idle = session.capture( 'idle', STATUS_REGION )

    # A part is nudged first, so that an undo has something to take back
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.key( 'ctrl+Right' )
    session.wait_title( r'^\*', 15 )

    session.key( 'd', 'k' )
    session.wait_idle( content )
    session.check_picture( 'stackup_shown', strip )

    # Ctrl+Z with the Stackup tab shown does not undo the nudge
    session.key( 'ctrl+z' )
    session.wait_idle( content )
    session.check( bool( session.window_title() ) and session.window_title().startswith( '*' ),
                   'Ctrl+Z in the Stackup tab undid the board edit' )
    session.check_picture( 'stackup_after_undo', strip )

    # Place > Track from the menu: the Board tab is shown first and the router starts
    session.key( 'alt+p' )
    session.wait_idle()
    session.key( 't' )
    session.wait_for_change( STATUS_REGION, idle )
    session.wait_idle( strip )
    session.check_picture( 'routing_strip', strip )
    session.check_picture( 'routing_status', STATUS_REGION )

    session.key( 'Escape' )
    session.wait_idle( STATUS_REGION )
    session.key( 'Escape' )
    session.wait_idle( STATUS_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'tab_returns_for_command' ) )

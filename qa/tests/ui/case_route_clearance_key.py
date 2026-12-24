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
Ctrl+W in a route (R7 stage 1, #516): the clearance outline of the route in hand on or off for the session, as in
Altium. On route_keys_two's board, in Route Single Track, a route is started in free space and laid to the right:

- Ctrl+W changes the picture of the route's head (its outline goes or comes) and does not fix the route;
- a route started again after Esc keeps the choice: the session's, not the route's;
- Ctrl+W again brings the first picture back;
- Esc ends each route and leaves the board as it was, since the key fixes nothing.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Free canvas between the board's pads and its long track (the track is at y 811, the canvas ends near y 870)
START = ( 450, 760 )
HEAD = ( 560, 760 )
# The route's head and the space round it, where its outline is drawn
HEAD_REGION = ( 410, 725, 200, 70 )
BOARD_REGION = ( 300, 700, 450, 160 )


def start_route( session ):
    """Route Single Track with the pointer on START, which starts a route there, then lay it to HEAD."""
    session.move( *START )
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()
    session.carry( START, HEAD )
    session.wait_idle( HEAD_REGION )


def end_route( session ):
    session.key( 'Escape' )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'route_keys_two.kicad_pcb' )
    session.move( 1000, 600 )
    session.wait_idle( BOARD_REGION )
    board = session.capture( 'board', BOARD_REGION )

    start_route( session )
    first = session.capture( 'first', HEAD_REGION )

    session.key( 'ctrl+w' )
    session.wait_idle( HEAD_REGION )
    toggled = session.capture( 'toggled', HEAD_REGION )

    session.check( session.pictures_differ( first, toggled ),
                   'Ctrl+W in the route did not change the outline of the route in hand' )

    end_route( session )
    session.move( 1000, 600 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( board, session.capture( 'after_first', BOARD_REGION ) ),
                   'the board changed: Ctrl+W fixed the route' )

    # The choice is the session's: a new route shows it from the start
    start_route( session )
    session.check( not session.pictures_differ( toggled, session.capture( 'again', HEAD_REGION ) ),
                   'a new route did not keep the outline as Ctrl+W left it' )

    session.key( 'ctrl+w' )
    session.wait_idle( HEAD_REGION )
    session.check( not session.pictures_differ( first, session.capture( 'back', HEAD_REGION ) ),
                   'Ctrl+W again did not bring the first outline back' )

    end_route( session )
    session.move( 1000, 600 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( board, session.capture( 'after_second', BOARD_REGION ) ),
                   'the board changed after the second route' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_clearance_key', demo = 'route_keys_two' ) )

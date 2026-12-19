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
Animate Pour Order in the Polygon Manager (#704), on a board with three pours (GND Top and GND Corner on F.Cu, GND
Bottom on B.Cu). Alt+M chooses each row of the list in turn, from the first, with the button reading Stop Animation;
it ends on the last row with the button as it was, and nothing marked modified. Pressed again and stopped at once
with Esc, it stays on the first row and the dialog stays open. Canceling the manager then leaves the board file as it
was. KICTIUM_POUR_ORDER_STEP=key holds each row until F8 moves it on, so no row can pass before its picture however
slowly the machine captures; the timer's half-second step is the unit test PourOrder.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
BOARD_FILE = 'polygon_rules.kicad_pcb'
STEP_KEY = 'F8'
# an empty part of the pour list, where the pointer rests so that no button shows its tooltip
LIST_EMPTY = ( 400, 500 )


def case( session, arguments ):
    session.env[ 'KICTIUM_POUR_ORDER_STEP' ] = 'key'
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = BOARD_FILE )

    board_path = os.path.join( session.project_directory, BOARD_FILE )

    with open( board_path, 'rb' ) as handle:
        board_before = handle.read()

    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    window = session.window_geometry( dialog )
    session.move( window[ 0 ] + LIST_EMPTY[ 0 ], window[ 1 ] + LIST_EMPTY[ 1 ] )
    session.wait_idle( None )
    opened = session.capture( 'opened', window )

    # The first row, and the button now stops it
    session.key( 'alt+m', window = dialog )
    session.wait_for_change( window, opened )
    session.wait_idle( None )
    session.check_picture( 'animating_first', window )

    # Each row in turn, held until the step key, then the end on the last, the button as it was
    first = session.capture( 'animating_first_state', window )
    session.key( STEP_KEY, window = dialog )
    session.wait_for_change( window, first )
    session.wait_idle( None )
    session.check_picture( 'animating_second', window )

    second = session.capture( 'animating_second_state', window )
    session.key( STEP_KEY, window = dialog )
    session.wait_for_change( window, second )
    session.wait_idle( None )
    third = session.capture( 'animating_third_state', window )

    session.key( STEP_KEY, window = dialog )
    session.wait_for_change( window, third )
    session.wait_idle( None )
    session.check_picture( 'animated_last', window )

    # Again, and Esc at once: it stops on the first row, and the dialog stays open
    last = session.capture( 'animated_last_state', window )
    session.key( 'alt+m', window = dialog )
    session.wait_for_change( window, last )
    session.wait_idle( None )
    started = session.capture( 'started_again_state', window )
    session.key( 'Escape', window = dialog )
    session.wait_for_change( window, started )
    session.wait_idle( None )
    session.check( session.find_window( DIALOG_TITLE ) is not None, 'Esc closed the manager instead of stopping' )
    session.check_picture( 'stopped', window )

    # Cancel the manager: the animation wrote nothing
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close' )

    with open( board_path, 'rb' ) as handle:
        session.check( handle.read() == board_before, 'animating the pour order changed ' + BOARD_FILE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_order_animation', demo = 'polygon_rules' ) )

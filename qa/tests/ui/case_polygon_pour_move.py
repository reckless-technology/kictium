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
Moving a pour (#298): M M (the Move menu's Move) on the selected pour drags it as its full solid shape: its outline goes
from the old position to the new one with nothing left behind, no outline-only draft is drawn, and a click to put it
down raises no repour prompt. The pour is drawn selected (white) while it moves. Altium also shows the selection's
handles then; Kictium's move draws none, which this case does not check.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 205, 984, 600 )
POINTER = ( 450, 650 )
# the small pour's top edge, on the demo board for the pour rules, in screen coordinates: a click on it selects the pour
EDGE = ( 236, 245 )
# the move's shift to the right, which clears the old position
SHIFT = 400
# a strip across the pour's top edge, whose line is a pure red the length of the edge (white once selected), and the line's length at least
EDGE_STRIP = ( 160, 240, 160, 10 )
OUTLINE_COLOR = ( 255, 0, 0 )
SELECTED_COLOR = ( 255, 255, 255 )
SELECTED_LENGTH = 60
OUTLINE_LENGTH = 100
# the heads-up display and the snap guides through the pointer, which are masked from the mid-move picture
MID_MOVE_MASKS = ( ( 0, 0, 500, 130 ), ( 582, 0, 36, 600 ), ( 0, 22, 984, 36 ) )


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = 'polygon_rules.kicad_pcb' )
    session.move( *POINTER )

    # pour them all, so the small pour is drawn as its full solid shape
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.check( session.horizontal_runs( EDGE_STRIP, OUTLINE_COLOR, OUTLINE_LENGTH ), 'the pour has an outline' )

    # select it by its edge and move it with M M (the Move menu's Move), to a place that clears the old one
    session.click( *EDGE )
    session.wait_idle( BOARD_REGION )
    session.key( 'm', 'm' )
    session.move( EDGE[0] + SHIFT // 2, EDGE[1] )
    session.move( EDGE[0] + SHIFT, EDGE[1] )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'mid_move', BOARD_REGION, masks = MID_MOVE_MASKS )

    # nothing stays at the old position: its outline is gone, and the pour is drawn at the new one
    moved_strip = ( EDGE_STRIP[0] + SHIFT, EDGE_STRIP[1], EDGE_STRIP[2], EDGE_STRIP[3] )
    session.check( not session.horizontal_runs( EDGE_STRIP, OUTLINE_COLOR, OUTLINE_LENGTH ),
                   'the pour leaves its outline at the old position' )
    session.check( session.horizontal_runs( moved_strip, SELECTED_COLOR, SELECTED_LENGTH ),
                   'the pour is drawn at the new position as its full shape' )

    # put it down: no dialog and no prompt
    session.click( EDGE[0] + SHIFT, EDGE[1] )
    session.wait_idle( BOARD_REGION )
    session.check( not session.search_windows( r'.*[Rr]epour.*' ), 'no repour prompt on release' )
    session.check( session.horizontal_runs( moved_strip, SELECTED_COLOR, SELECTED_LENGTH ),
                   'the pour is at the new position' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_move', demo = 'polygon_rules' ) )

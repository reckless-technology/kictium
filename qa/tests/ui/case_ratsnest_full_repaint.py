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
The ratsnest looks the same whichever parts of the canvas the last repaint redrew (#784). The OpenGL canvas draws the
ratsnest on its overlay, composited over the board, but every buffer shares one depth buffer, and the pad numbers and
net names are drawn nearer than the ratsnest: a repaint that redrew the board and the overlay together hid the ratsnest
behind the pads, where one that redrew only the overlay drew it over them (seen in polygon_pours_menu's shelved picture
as a different ratsnest). The case places a pour and shelves every pour (T G H), the demo's own among them, so that the
ratsnest crosses rows of pads. A move of the pointer then ends on a repaint of the overlay alone, and a pan away and
back ends on one of everything, with the pointer where it was: the two pictures must match. They are compared only
within the run.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 205, 984, 600 )
CORNERS = ( ( 300, 300 ), ( 600, 300 ), ( 600, 500 ), ( 300, 500 ) )
POINTER = ( 450, 650 )
# a right-button drag pans; the second drag brings the view back to where it was, and leaves the pointer at PAN_FROM
PAN_FROM = ( 700, 450 )
PAN_TO = ( 760, 450 )


def settle( session, pointer = POINTER ):
    session.wait_idle( BOARD_REGION )
    session.move( *pointer )
    session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    # a pour, placed (it is poured at once) with placement ended by a second right-click, then shelved
    session.key( 'p', 'g' )

    for corner in CORNERS:
        session.click( *corner )

    session.click( *CORNERS[2], button = 3 )
    session.click( *CORNERS[0], button = 3 )
    settle( session )
    session.key( 't', 'g', 'h' )
    settle( session )

    # a move of the pointer repaints the overlay, with the ratsnest, and keeps the board as it was drawn before
    settle( session, PAN_FROM )
    overlay_only = session.capture( 'overlay_only', BOARD_REGION )

    # a pan repaints the board and the overlay together; nothing moves the pointer after it
    session.drag( *PAN_FROM, *PAN_TO, button = 3 )
    session.wait_idle( BOARD_REGION )
    session.drag( *PAN_TO, *PAN_FROM, button = 3 )
    session.wait_idle( BOARD_REGION )
    full = session.capture( 'full_repaint', BOARD_REGION )

    session.check( not session.pictures_differ( overlay_only, full ),
                   'the ratsnest is drawn the same after a repaint of the whole canvas' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'ratsnest_full_repaint' ) )

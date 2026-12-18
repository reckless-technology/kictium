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
Keys during Place > Polygon Pour (P G) placement leave the rubber band at the snapped pointer (#788): the tool snaps the
cursor only for the pointer's events, and a key is given the position where the cursor was last forced. With two
corners placed and the pointer parked off the grid, a tap of Ctrl (the angle-snap modifier) changes nothing, and
Backspace (remove the last corner) followed by the pointer's return gives the picture of one corner placed.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_polygon_pour_tab_pause import BOARD_REGION, CORNERS, HUD_MASK

# off the grid and off any anchor of the demo board
PARKED = ( 233, 617 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    masks = ( HUD_MASK, )

    session.key( 'p', 'g' )
    session.click( *CORNERS[0] )
    session.move( *PARKED )
    session.wait_idle( BOARD_REGION )
    one_corner = session.capture( 'one_corner', BOARD_REGION )

    session.click( *CORNERS[1] )
    session.move( *PARKED )
    session.wait_idle( BOARD_REGION )
    two_corners = session.capture( 'two_corners', BOARD_REGION )
    session.check( session.pictures_differ( one_corner, two_corners, masks = masks ),
                   'the second corner changed the picture' )

    # the angle-snap modifier tapped: the rubber band stays where the snapped pointer puts it
    session.key( 'ctrl' )
    session.wait_editor_quiet()
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( two_corners, session.capture( 'after_ctrl', BOARD_REGION ),
                                                masks = masks ),
                   'a tap of Ctrl left the rubber band at the snapped pointer' )

    # Backspace removes the last corner and takes the pointer to it; back at the parked point the picture is the one
    # of a single corner
    session.key( 'BackSpace' )
    session.wait_editor_quiet()
    session.move( *PARKED )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( one_corner, session.capture( 'after_backspace', BOARD_REGION ),
                                                masks = masks ),
                   'Backspace removed the last corner and the rubber band follows the snapped pointer' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_keys' ) )

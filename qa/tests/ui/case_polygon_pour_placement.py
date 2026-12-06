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
Place > Polygon Pour (P G): placement starts at once with no dialog, the heads-up display names the corner mode, four
clicks and a right-click close the shape and leave placement active (the display still says so), one Ctrl+Z removes the
whole new pour (the board is the picture it was before), and a right-click with no shape under way ends placement.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the board, and the corners of the pour, on the demo board zoomed to fit
BOARD_REGION = ( 36, 205, 984, 600 )
CORNERS = ( ( 300, 300 ), ( 600, 300 ), ( 600, 500 ), ( 300, 500 ) )
# the snap guides through the pointer after the last click, a band across and a band down (in the board picture's own
# coordinates), which are masked from the before-and-after comparisons
POINTER_MASKS = ( ( 0, 286, 984, 18 ), ( 556, 0, 18, 600 ) )
# the heads-up display, at the board picture's top left, which says something else while placing
HUD_MASK = ( 0, 0, 400, 130 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    # the heads-up display with its last row, which names the corner mode
    hud_region = ( 38, 108, 400, 120 )

    session.move( *CORNERS[2] )
    session.wait_idle( hud_region )
    before = session.capture( 'before', BOARD_REGION )

    # P G: no dialog opens, the display names the corner mode
    session.key( 'p', 'g' )
    session.wait_idle( hud_region )
    session.check( not session.search_windows( r'.*Properties.*' ), 'no zone properties dialog opens' )
    session.check_picture( 'prompt', hud_region )

    # four corners, then a right-click closes the shape
    for corner in CORNERS:
        session.click( *corner )

    session.click( *CORNERS[2], button = 3 )
    session.wait_idle( BOARD_REGION )
    placed = session.capture( 'placed', BOARD_REGION )
    session.check( session.pictures_differ( before, placed, masks = POINTER_MASKS + ( HUD_MASK, ) ), 'the pour is on the board' )
    session.check_picture( 'placed', BOARD_REGION, masks = POINTER_MASKS + ( HUD_MASK, ) )

    # placement stays active
    session.check_picture( 'prompt_after_close', hud_region )

    # one undo removes the whole pour
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    after = session.capture( 'after_undo', BOARD_REGION )
    session.check( not session.pictures_differ( before, after, masks = POINTER_MASKS + ( HUD_MASK, ) ),
                   'one Ctrl+Z removes the whole pour' )

    # a right-click with nothing under way ends placement
    session.click( *CORNERS[0], button = 3 )
    session.wait_idle( hud_region )
    session.check_picture( 'ended', hud_region )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_placement' ) )

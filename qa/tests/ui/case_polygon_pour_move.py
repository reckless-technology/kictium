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
Moving a pour (#298): M M (the Move menu's Move) on the selected pour moves it with the pointer, drawn as its filled
shape in the selected look: the heads-up display shows the offset, the pour's fill is at the new place and gone from
the old one (which shows what lay under it), and a click to put it down raises no repour prompt. The big GND Top pour of
the pour rules board is moved because it has a fill of its own; the small GND Corner pour inside it has none, as a pour
of higher priority covers it. The selection's vertex handles (#718) are drawn on the moving pour, at its moved corners
and edge midpoints and not at the old ones, and the normal handles are back at the new place once it is put down.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 205, 984, 600 )
POINTER = ( 450, 650 )
# After zooming out twice with the pointer at POINTER, on the pour rules demo board, in screen coordinates: the big
# pour's top edge, where a click selects it, and what the move shifts it by, to the right, partly off the board
EDGE = ( 600, 282 )
SHIFT = 300
# a point inside the big pour at its old place and clear of its new one, and a point inside its new place, off the
# board
OLD_ONLY = ( 450, 450 )
NEW_ONLY = ( 900, 450 )
# the colors there: the big pour's fill, the bottom pour's under it, black for nothing, and the moving pour's fill
POUR_COLOR = ( 89, 26, 73 )
UNDER_COLOR = ( 34, 34, 97 )
EMPTY_COLOR = ( 0, 0, 0 )
MOVING_COLOR = ( 63, 25, 25 )
# the handles of the big pour at rest (its four corners and four edge midpoints) in screen coordinates, white squares,
# and how far the move has carried them: the shift is 23.6783 mm at this zoom, which is the grid's, not SHIFT's. The
# right edge's handles are carried off the canvas (it ends at x 1015), so only the points that stay on it are looked for
HANDLE_COLOR = ( 255, 255, 255 )
HANDLE_POINTS = ( ( 346, 283 ), ( 572, 283 ), ( 797, 283 ), ( 346, 445 ), ( 797, 445 ), ( 346, 608 ), ( 572, 608 ),
                  ( 797, 608 ) )
HANDLE_SHIFT = 296
CANVAS_RIGHT = 1015
# the heads-up display, which says what the move has done
HUD_REGION = ( 36, 205, 500, 130 )
# masked from the mid-move picture: the heads-up display, the snap guides at the start and at the pointer, and the
# pour's top edge
MID_MOVE_MASKS = ( ( 0, 0, 500, 130 ), ( 550, 0, 28, 600 ), ( 850, 0, 28, 600 ), ( 0, 66, 984, 24 ) )


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = 'polygon_rules.kicad_pcb' )
    session.move( *POINTER )

    # pour them all, so that the pours are filled, and zoom out so that there is room beside the big pour
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )
    # each zoom warps the pointer to the canvas' center (center on zoom), so the pointer is put back only once the
    # zooms are drawn, or a late warp takes it away again (#854)
    session.key( 'Next', 'Next' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.wait_for_pixel( OLD_ONLY[0], OLD_ONLY[1], POUR_COLOR, 'the big pour to be filled', tolerance = 6 )
    session.wait_for_pixel( NEW_ONLY[0], NEW_ONLY[1], EMPTY_COLOR, 'nothing beside the board' )

    # select it by its edge and move it with M M (the Move menu's Move). The heads-up display's lines change when the
    # tool is armed and again when the pointer has moved the pour, which are waited for
    session.click( *EDGE )
    session.wait_idle( BOARD_REGION )
    selected_hud = session.capture( 'selected_hud', HUD_REGION )
    session.key( 'm', 'm' )
    session.wait_for_change( HUD_REGION, selected_hud )
    session.wait_idle( BOARD_REGION )
    armed_hud = session.capture( 'armed_hud', HUD_REGION )
    session.carry( EDGE, ( EDGE[0] + SHIFT, EDGE[1] ), steps = 8 )
    session.wait_for_change( HUD_REGION, armed_hud )
    session.wait_idle( BOARD_REGION )

    # the pour's fill is at the new place, and gone from the old one, where what lay under it shows
    session.wait_for_pixel( NEW_ONLY[0], NEW_ONLY[1], MOVING_COLOR, 'the moving pour to be filled', tolerance = 6 )
    session.wait_for_pixel( OLD_ONLY[0], OLD_ONLY[1], UNDER_COLOR, 'the old place to show what lay under the pour',
                            tolerance = 6 )

    # the pour's handles are drawn on the moving shape, at its moved corners and midpoints, and none are left at the old
    # ones. A handle is a white square, which nothing else on the board is
    for x, y in HANDLE_POINTS:
        if x + HANDLE_SHIFT < CANVAS_RIGHT:
            session.wait_for_pixel( x + HANDLE_SHIFT, y, HANDLE_COLOR, 'a handle at the moved point %d,%d' % ( x, y ),
                                    tolerance = 4 )
        seen = session.pixel( x, y )
        session.check( seen != HANDLE_COLOR, 'no handle is left at the old point %d,%d (%s)' % ( x, y, str( seen ) ) )

    session.check_picture( 'mid_move', BOARD_REGION, masks = MID_MOVE_MASKS )

    # put it down: no dialog and no prompt, and it stays at the new place
    session.click( EDGE[0] + SHIFT, EDGE[1] )
    session.wait_idle( BOARD_REGION )
    session.check( not session.search_windows( r'.*[Rr]epour.*' ), 'no repour prompt on release' )
    session.wait_for_pixel( OLD_ONLY[0], OLD_ONLY[1], UNDER_COLOR, 'the old place to stay empty', tolerance = 6 )

    # the normal handles are back, at the new place, and none at the old
    for x, y in HANDLE_POINTS:
        if x + HANDLE_SHIFT < CANVAS_RIGHT:
            session.wait_for_pixel( x + HANDLE_SHIFT, y, HANDLE_COLOR, 'the handle back at %d,%d' % ( x, y ),
                                    tolerance = 4 )
        seen = session.pixel( x, y )
        session.check( seen != HANDLE_COLOR, 'no handle at the old point %d,%d after the drop (%s)' % ( x, y,
                                                                                                         str( seen ) ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_move', demo = 'polygon_rules' ) )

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
Moving a pour (#298): M M (the Move menu's Move) on the selected pour moves it with the pointer: the heads-up display
shows the offset, the pour's outline is drawn at the new place and is gone from the old one, nothing else is left
behind, and a click to put it down raises no repour prompt. What the moving pour looks like inside (the 2026-11-30
comment says a full solid fill with handles) is not checked: it is drawn as a hatched outline without a fill, and
without handles, which differs from that comment.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 205, 984, 600 )
POINTER = ( 450, 650 )
# After zooming out twice with the pointer at POINTER, on the pour rules demo board, in screen coordinates: the top
# edge of the small pour, where a click selects it, and the small pour's place with a margin
EDGE = ( 420, 303 )
OLD_PLACE = ( 360, 296, 120, 94 )
# the move's shift to the right, which takes the pour off the big pour and the board, and the place it goes to
SHIFT = 480
NEW_PLACE = ( OLD_PLACE[0] + SHIFT, OLD_PLACE[1], OLD_PLACE[2], OLD_PLACE[3] )
# a place inside the big pour clear of the small one, as large as the old place
PLAIN_PLACE = ( 500, 450, 120, 94 )
# the heads-up display, which says what the move has done
HUD_REGION = ( 36, 205, 500, 130 )
# the snap guides through the pointer, in each region's own coordinates, and the heads-up display in the picture
# (the move's start point keeps its guides at the old place, a band across and a band down)
OLD_GUIDES = ( ( 0, 0, 120, 18 ), ( 0, 0, 30, 94 ) )
NEW_GUIDES = ( ( 0, 0, 120, 18 ), ( 50, 0, 20, 94 ) )
MID_MOVE_MASKS = ( ( 0, 0, 500, 130 ), ( 850, 0, 20, 600 ), ( 0, 90, 984, 20 ) )


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = 'polygon_rules.kicad_pcb' )
    session.move( *POINTER )

    # pour them all, so the small pour is poured, and zoom out so that there is room beside the big pour
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )
    session.key( 'Next', 'Next' )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    empty_new = session.capture( 'empty_new', NEW_PLACE )
    plain = session.capture( 'plain', PLAIN_PLACE )
    old_before = session.capture( 'old_before', OLD_PLACE )
    session.check( session.pictures_differ( plain, old_before ), 'the small pour is at its old place' )

    # select it by its edge and move it with M M (the Move menu's Move), off the big pour. The heads-up display's last
    # lines change when the tool is armed and again when the pointer has moved it, which are waited for
    hud = HUD_REGION
    session.click( *EDGE )
    session.wait_idle( BOARD_REGION )
    selected_hud = session.capture( 'selected_hud', hud )
    session.key( 'm', 'm' )
    session.wait_for_change( hud, selected_hud )
    session.wait_idle( BOARD_REGION )
    armed_hud = session.capture( 'armed_hud', hud )
    session.carry( EDGE, ( EDGE[0] + SHIFT, EDGE[1] ), steps = 8 )
    session.wait_for_change( hud, armed_hud )
    session.wait_idle( BOARD_REGION )

    # the pour is drawn at the new place, and the pointer's snap guides there are masked
    new_now = session.capture( 'new_now', NEW_PLACE )
    session.check( session.pictures_differ( empty_new, new_now, masks = NEW_GUIDES ),
                   'the pour is not drawn at the new place' )
    session.check_picture( 'mid_move', BOARD_REGION, masks = MID_MOVE_MASKS )

    # nothing stays at the old place: it looks like the big pour alone, with no outline of the small pour in any color
    old_now = session.capture( 'old_now', OLD_PLACE )
    session.check( not session.pictures_differ( plain, old_now, threshold = 40, masks = OLD_GUIDES ),
                   'something stays at the old place' )

    # put it down: no dialog and no prompt, and it stays at the new place
    session.click( EDGE[0] + SHIFT, EDGE[1] )
    session.wait_idle( BOARD_REGION )
    session.check( not session.search_windows( r'.*[Rr]epour.*' ), 'no repour prompt on release' )
    session.check( session.pictures_differ( empty_new, session.capture( 'new_dropped', NEW_PLACE ),
                                            masks = NEW_GUIDES ),
                   'the pour is at the new place' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_move', demo = 'polygon_rules' ) )

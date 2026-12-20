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
Shift+R while moving a part (#295). It toggles Component Re-route, which the heads-up display reports as
"[Component Re-route : On]" or "Off": with it on the part's tracks follow it (the router's footprint drag carries the
move), a second Shift+R gives the move back and leaves the tracks, and a drop in either state is one undo step. The
setting lasts, so the next move of a part starts on the router's drag at once. Then Axes in the Ctrl+E panel: the point
being carried aligns with the pads it passes, a thin line runs from them to a ring at the pointer, the status bar names
them in brackets, and the line reads against the canvas by luminance.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.reroute import ( ALIGNED_AT, AXES_BOX, BOARD_REGION, CARRIED_TO, HUD_REGION, PART_POINT, PART_REGION,
                                REROUTE_ROW, STATUS_REGION, settle_at, toggle_reroute )

CARRIED_FURTHER = ( 362, 421 )
# WCAG contrast the line must have against the canvas beside it, which is luminance and not hue
MINIMUM_CONTRAST = 4.5


def case( session, arguments ):
    session.start_editor( 'pcb' )
    before = session.capture( 'before', PART_REGION )

    # Off is how a move starts, and the display says so
    session.key( 'm', 'c' )
    session.click( *PART_POINT )
    session.carry( PART_POINT, CARRIED_TO )
    plain = session.capture( 'plain_board_taken', PART_REGION )
    off_row = session.capture( 'off_row_taken', REROUTE_ROW )
    session.check_picture( 'reroute_off_hud', HUD_REGION )

    # Shift+R: the router's drag takes the move over, the part has not moved on the screen, and its tracks follow it
    toggle_reroute( session, CARRIED_TO )
    session.check_picture( 'reroute_on_hud', HUD_REGION )
    session.carry( CARRIED_TO, CARRIED_FURTHER )
    session.check_picture( 'reroute_on_board', PART_REGION, fuzz = 4.0, threshold = 300 )
    followed = session.capture( 'followed_board_taken', PART_REGION )
    session.check( session.pictures_differ( plain, followed, fuzz = 4.0, threshold = 30 ),
                   'the board looks the same with the tracks following as without' )

    # Shift+R again gives the move back, and the tracks stay where they were
    toggle_reroute( session, CARRIED_FURTHER, off_row )
    session.check_picture( 'reroute_off_again_hud', HUD_REGION )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )
    session.key( 'Escape' )
    session.key( 'Escape' )  # the third clears the selection that is left
    session.move( 801, 500 )
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( before, session.capture( 'escaped_taken', PART_REGION ) ),
                   'Esc did not put everything back' )

    # A drop with re-route on, then one undo, puts the part and its tracks back
    session.key( 'm', 'c' )
    session.click( *PART_POINT )
    session.carry( PART_POINT, CARRIED_TO )
    toggle_reroute( session, CARRIED_TO )
    session.carry( CARRIED_TO, CARRIED_FURTHER )
    session.click( *CARRIED_FURTHER )
    session.wait_idle( BOARD_REGION )
    session.move( 800, 500 )
    dropped = session.capture( 'dropped_board_taken', PART_REGION )
    session.check_picture( 'dropped_board', PART_REGION, fuzz = 4.0, threshold = 300 )
    session.check( session.pictures_differ( before, dropped, fuzz = 4.0, threshold = 30 ),
                   'the drop did not move the part' )
    session.key( 'ctrl+z' )
    session.key( 'Escape' )  # the part stays selected after an undo, which draws it differently
    session.move( 801, 500 )
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( before, session.capture( 'undone_taken', PART_REGION ) ),
                   'one undo did not put the part and its tracks back' )

    # The setting lasts: the next move of a part starts on the router's drag, and Shift+R gives it back
    session.key( 'm', 'c' )
    session.click( *PART_POINT )
    session.carry( PART_POINT, CARRIED_TO )
    session.check_picture( 'lasts_hud', HUD_REGION )
    toggle_reroute( session, CARRIED_TO, off_row )
    session.check_picture( 'lasts_off_hud', HUD_REGION )

    # Axes, from Ctrl+E's panel (the move is the plain one again): the point aligns with the pads it passes
    session.key( 'ctrl+e' )
    time.sleep( 1.5 )
    session.click( *AXES_BOX )
    time.sleep( 0.5 )
    session.key( 'Escape' )
    session.carry( CARRIED_TO, ( 330, 330 ) )
    session.carry( ( 330, 330 ), ALIGNED_AT )
    settle_at( session, ALIGNED_AT )
    session.check_picture( 'axes_status', session.region( STATUS_REGION ) )
    named = session.capture( 'axes_status_taken', session.region( STATUS_REGION ) )
    session.check_picture( 'axes_board', ( 190, 290, 300, 100 ), fuzz = 4.0, threshold = 200 )

    # the line from the aligned pad to the pointer reads against the canvas by luminance: a pixel of the row the
    # pointer is on, between the parts on that row, against the one beside it
    row_y = ALIGNED_AT[1]
    best = 0.0

    for y in range( row_y - 4, row_y + 5 ):
        line = session.pixel( 600, y )
        beside = session.pixel( 600, y + 6 )
        best = max( best, harness.contrast_ratio( line, beside ) )

    session.check( best >= MINIMUM_CONTRAST, 'the axis line has contrast %.1f against the canvas, under %.1f'
                   % ( best, MINIMUM_CONTRAST ) )

    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )
    session.check( session.pictures_differ( named, session.capture( 'axes_status_cleared_taken',
                                                                      session.region( STATUS_REGION ) ) ),
                   'the status bar still names the objects the pointer was aligned to' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_reroute' ) )

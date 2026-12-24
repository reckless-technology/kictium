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
Shift+R while sliding a selected track with the mouse (ROUTER_TOOL::InlineDrag; R2, #517). The track of route_keys_two's
board is selected, the left button is pressed on it and held, and the drag starts:

- pulled off its line, Shift+R starts the drag again in the next mode with the pointer where it is: the display names
  the new mode at once, with no further move, and the board and the display are what a drag started in that mode and
  pulled to the same place shows;
- pressed before the drag has moved, Shift+R leaves the track where it was, not where an earlier drag ended.

Each drag is ended with Esc, which puts the track back, before the button is released. The pointer is one XTest
connection for the whole gesture, paced by the editor's trace of the moves it handled, as in ui_move_reroute_drag.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.motion_sampling import Pointer

TRACK_POINT = ( 300, 811 )
PULL = ( 300, 831 )

# The drag starts at the second move: the first is inside the 8 px drag threshold
START_STEPS = ( ( 300, 816 ), ( 300, 822 ) )

HUD_REGION = ( 38, 110, 620, 240 )
BOARD_REGION = ( 150, 740, 320, 140 )

MOTION_WAIT_SECONDS = 3
MOTION = re.compile( r'input-motion \d+ (-?\d+) (-?\d+)' )


class HandledMotions:
    """The pointer moves the editor has handled, from its trace (WXTRACE=KICAD_INPUT_TIMES)."""

    def __init__( self, path ):
        self.trace = harness.TraceFollower( path )
        self.points = []

    def mark( self ):
        self.poll()
        return len( self.points )

    def poll( self ):
        for line in self.trace.new_lines():
            found = MOTION.search( line )

            if found:
                self.points.append( ( int( found.group( 1 ) ), int( found.group( 2 ) ) ) )

    def wait( self, is_done, seconds ):
        give_up = time.monotonic() + seconds * harness.TIME_SCALE

        while True:
            self.poll()

            if is_done():
                return True

            if time.monotonic() >= give_up:
                return False

            time.sleep( 0.001 )


def shift_r( session ):
    """Shift+R, with the button still held."""
    session._run( [ 'xdotool', 'key', '--window', str( session.window_id ), '--clearmodifiers', 'shift+r' ] )
    session.wait_input_handled()
    session.wait_editor_quiet()


def held_drag( session, name, is_pulled, is_pressed ):
    """
    Select the track, press on it and start the drag, pull it to PULL when `is_pulled`, and press Shift+R when
    `is_pressed`. Return the pictures ( board, display ) before the press and after it (the same when not pressed);
    Esc then ends the drag and the button is released.
    """
    session.click( *TRACK_POINT )
    session.wait_idle( BOARD_REGION )
    session.wait_editor_quiet()

    pointer = Pointer( session.display )
    motions = HandledMotions( session.editor_log )
    where = [ None ]

    def move_to( point ):
        mark = motions.mark()
        pointer.move( *point )

        if point != where[0]:
            motions.wait( lambda: point in motions.points[mark:], MOTION_WAIT_SECONDS )

        where[0] = point
        session.wait_input_handled()

    def pictures( suffix ):
        session.wait_editor_quiet()
        return ( session.capture( '%s_%s_board' % ( name, suffix ), BOARD_REGION ),
                 session.capture( '%s_%s_hud' % ( name, suffix ), HUD_REGION ) )

    try:
        move_to( TRACK_POINT )
        pointer.press()
        session.wait_input_handled()

        for point in START_STEPS:
            move_to( point )

        if is_pulled:
            for step in range( 1, 5 ):
                move_to( ( PULL[0], START_STEPS[-1][1] + ( PULL[1] - START_STEPS[-1][1] ) * step // 4 ) )

        before = pictures( 'before' )
        after = before

        if is_pressed:
            shift_r( session )
            after = pictures( 'after' )

        session._run( [ 'xdotool', 'key', '--window', str( session.window_id ), 'Escape' ] )
        session.wait_input_handled()
    finally:
        pointer.release()
        pointer.close()

    session.wait_editor_quiet()
    return before, after


def case( session, arguments ):
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = 'KICAD_INPUT_TIMES'
    # A press held still for longer than this is a long press, which opens the clarification menu (#905)
    session.advanced_settings['DisambiguationTime'] = 10000
    session.start_editor( 'pcb', project_file = 'route_keys_two.kicad_pcb' )
    session.move( 800, 500 )
    untouched = session.capture( 'untouched', BOARD_REGION )

    # Pulled, then Shift+R: the drag in the next mode, at once
    ( board_before, hud_before ), ( board_pressed, hud_pressed ) = held_drag( session, 'pressed', True, True )

    session.check( session.pictures_differ( hud_before, hud_pressed ),
                   'Shift+R while dragging did not change the display: it went on naming the mode it had' )

    # A drag started in that mode (Shift+R leaves it set) and pulled to the same place
    ( board_started, hud_started ), _ = held_drag( session, 'started', True, False )

    session.check( not session.pictures_differ( hud_pressed, hud_started ),
                   'after Shift+R the display was not what a drag started in the new mode shows' )
    session.check( not session.pictures_differ( board_pressed, board_started ),
                   'after Shift+R the board was not what a drag started in the new mode shows' )

    # Shift+R before the drag has moved: the track stays where it is, though the last drag ended at PULL
    ( board_still, _ ), ( board_still_pressed, _ ) = held_drag( session, 'still', False, True )

    session.check( not session.pictures_differ( board_still, board_still_pressed ),
                   'Shift+R before the drag moved took the track away from where it was' )

    session.move( 800, 500 )
    session.check( not session.pictures_differ( untouched, session.capture( 'ended', BOARD_REGION ) ),
                   'the board was not as it started after the drags were ended with Esc' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_inline_drag_mode', demo = 'route_keys_two' ) )

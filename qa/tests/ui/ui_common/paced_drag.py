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
A drag paced by the editor, not by a clock. The pointer is one XTest connection that stays open for the whole gesture (a
pointer moved by a later xdotool process while the button is held is not delivered to the editor), and it goes on only
when the editor has taken in what it was sent: a move waits for its line in the editor's trace, and each move and each
key waits until nothing is unread and no thread of the editor is running or waiting for a processor, which is when the
move tool or the other loop has started and primed itself. A gesture sent on a clock, as one process with fixed sleeps,
ran ahead of an editor that a neighbor's job had starved: a move sent while the move tool started was lost, and the
shove the router makes depends on the path it was given.

The case starts the editor with the environment of trace_input().
"""

import re
import time

import kicad_ui_harness as harness
from ui_common.motion_sampling import Pointer

MOTION_WAIT_SECONDS = 3
MOTION = re.compile( r'input-motion \d+ (-?\d+) (-?\d+)' )


def trace_input( session ):
    """Have the editor trace the pointer moves it handles, which a PacedDrag waits for."""
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = 'KICAD_INPUT_TIMES'


class HandledMotions:
    """
    The pointer moves the editor has handled, from its trace (WXTRACE=KICAD_INPUT_TIMES): the point the pointer was at
    when each was handled.
    """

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
        """Wait until is_done() is true of the motions handled, for at most the seconds; whether it became true."""
        give_up = time.monotonic() + seconds * harness.TIME_SCALE

        while True:
            self.poll()

            if is_done():
                return True

            if time.monotonic() >= give_up:
                return False

            time.sleep( 0.001 )


class PacedDrag:
    """The left button and the pointer of one gesture, which begins with press_at() and ends with release()."""

    def __init__( self, session ):
        session.wait_editor_quiet()
        session.focus()
        self.session = session
        self.pointer = Pointer( session.display )
        self.motions = HandledMotions( session.editor_log )
        self.at = None

    def __enter__( self ):
        return self

    def __exit__( self, *exception ):
        self.pointer.close()

    def move_to( self, point ):
        mark = self.motions.mark()
        self.pointer.move( *point )

        if point != self.at:
            # a move to the point the pointer is on is not an event, so only a move to another point is waited for
            self.motions.wait( lambda: point in self.motions.points[mark:], MOTION_WAIT_SECONDS )

        self.at = point

    def press_at( self, point ):
        self.move_to( point )
        self.session.wait_input_handled()
        self.pointer.press()
        self.session.wait_input_handled()

    def stretch( self, target ):
        """Drag to the target in four moves."""
        start = self.at

        for step in range( 1, 5 ):
            x = start[0] + ( target[0] - start[0] ) * step // 4
            y = start[1] + ( target[1] - start[1] ) * step // 4
            self.move_to( ( x, y ) )
            self.session.wait_input_handled()

    def key( self, key ):
        """Press a key with the button down, then move a pixel and back, for the tool which the key hands over to."""
        self.session._run( [ 'xdotool', 'key', '--window', str( self.session.window_id ), key ] )
        self.session.wait_input_handled()
        at = self.at

        for point in ( ( at[0] + 1, at[1] ), at ):
            self.move_to( point )
            self.session.wait_input_handled()

    def release( self ):
        self.pointer.release()

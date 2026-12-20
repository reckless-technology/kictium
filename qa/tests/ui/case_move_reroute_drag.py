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
Component Re-route (Shift+R) on a left-drag move: the part is selected, the left button is pressed on it and held while
the pointer drags it, Shift+R is pressed with the button still down and the drag carries on, and the release drops the
part. The click-to-pick-up move of ui_move_reroute ends on a click; this one ends on the button's release, which has to
commit in whichever loop the move is in after any number of hand-overs. Each drop must move the part (and, in the
router, its tracks), and one undo must put the board back.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import re
import time

import kicad_ui_harness as harness
from ui_common.motion_sampling import Pointer
from ui_common.reroute import BOARD_REGION, FIRST_STRETCH, PART_POINT, PART_REGION, SECOND_STRETCH, undo_and_compare

# the heads-up display, 20 px taller than ui_common.reroute.HUD_REGION
HUD_REGION = ( 38, 108, 420, 220 )
# R16's two pads where the part starts, the body between them masked: a drop that moves the part takes the pads from
# there, and a part left in place shows them as it did, selected or not (a track's highlight or the reference text
# chosen in a menu changes the picture of the part's area, but not the pads)
PADS_AT_START = ( 311, 409, 73, 13 )
PADS_AT_START_MASK = ( 13, 0, 47, 13 )
# how many of the pads' 338 unmasked pixels a drop must change from each: a moved part changes 259 from the part not
# selected and 266 from it selected, and one left in place 1 or none from the one it looks like
PADS_MOVED_PIXELS = 169
MOTION_WAIT_SECONDS = 3
MOTION = re.compile( r'input-motion \d+ (-?\d+) (-?\d+)' )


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


def left_drag( session, toggles, name ):
    """
    Press on the part, drag, press Shift+R `toggles` times with the button down, drag on, release. The picture of the
    board after the release is returned.

    The pointer is one XTest connection that stays open for the whole gesture (a pointer moved by a later xdotool
    process while the button is held is not delivered to the editor), and it goes on only when the editor has taken in
    what it was sent, not when a clock says it should have: a move waits for its line in the editor's trace, and each
    move and each Shift+R waits until nothing is unread and no thread of the editor is running or waiting for a
    processor, which is when the move tool or the other loop has started and primed itself. A gesture sent on a clock,
    as one process with fixed sleeps, ran ahead of an editor that a neighbor's job had starved: a move sent while the
    move tool started was lost, and the shove the router makes depends on the path it was given.

    Pacing the gesture by the editor makes the press last as long as the editor takes: the drag starts at the second
    move (the first, 5 px, is inside the 8 px drag threshold), and a press held still for the long-press time is a
    long press, which opens the clarification menu for the part, its reference text and the track under it. The menu
    takes the pointer for the rest of the gesture and the release chooses an entry, so the part is not moved (#905).
    The case lifts the long-press time to its maximum (DisambiguationTime, 10 s), as the harness does the router's
    wall-clock limits.
    """
    session.wait_editor_quiet()
    session.focus()
    pointer = Pointer( session.display )
    motions = HandledMotions( session.editor_log )
    where = [ None ]

    def move_to( point ):
        mark = motions.mark()
        pointer.move( *point )

        if point != where[0]:
            # a move to the point the pointer is on is not an event, so only a move to another point is waited for
            motions.wait( lambda: point in motions.points[mark:], MOTION_WAIT_SECONDS )

        where[0] = point

    def stretch( target ):
        start = where[0]

        for step in range( 1, 5 ):
            x = start[0] + ( target[0] - start[0] ) * step // 4
            y = start[1] + ( target[1] - start[1] ) * step // 4
            move_to( ( x, y ) )
            session.wait_input_handled()

    try:
        move_to( PART_POINT )
        session.wait_input_handled()
        pointer.press()
        session.wait_input_handled()
        where[0] = PART_POINT
        stretch( FIRST_STRETCH )

        for _ in range( toggles ):
            session._run( [ 'xdotool', 'key', '--window', str( session.window_id ), '--clearmodifiers', 'shift+r' ] )
            session.wait_input_handled()
            stretch( ( where[0][0] + 1, where[0][1] ) )
            stretch( where[0] )

        stretch( SECOND_STRETCH )
        pointer.release()
    finally:
        pointer.close()

    session.wait_editor_quiet()
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    return session.capture( name + '_dropped_taken', PART_REGION )


def capture_pads( session, name ):
    """The picture of R16's pads where the part starts, with the pointer parked away from them."""
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    return session.capture( name + '_pads', PADS_AT_START )


def check_moved( session, unmoved, name, message ):
    """
    Fail with the message unless the drop took R16's pads from where they started: the picture of them now must differ
    in most of their pixels from each picture in `unmoved` (the part not selected, and selected), so neither the part's
    highlight nor anything chosen in its place passes for a move.
    """
    dropped = session.capture( name + '_dropped_pads', PADS_AT_START )

    for picture in unmoved:
        changed = session.compare_files( dropped, picture, fuzz = 4.0, masks = [ PADS_AT_START_MASK ] )
        session.check( changed > PADS_MOVED_PIXELS, '%s (%d of the pads\' pixels changed from %s, at least %d must)'
                       % ( message, changed, os.path.basename( picture ), PADS_MOVED_PIXELS + 1 ) )


def case( session, arguments ):
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = 'KICAD_INPUT_TIMES'
    # A press the editor holds still for longer than this is a long press, whatever the case meant (left_drag; #905)
    session.advanced_settings['DisambiguationTime'] = 10000
    session.start_editor( 'pcb' )
    before = session.capture( 'before', PART_REGION )
    pads_before = capture_pads( session, 'before' )

    def select_part():
        """Select R16 and return the picture of its pads selected."""
        session.click( *PART_POINT )
        session.wait_idle( BOARD_REGION )
        return capture_pads( session, 'selected' )

    # Without Shift+R: a plain left-drag move, the tracks stay
    pads_selected = select_part()
    plain = left_drag( session, 0, 'plain' )
    check_moved( session, [ pads_before, pads_selected ], 'plain', 'plain: the drop did not move the part' )
    undo_and_compare( session, before, 'plain' )

    # One Shift+R: the router's drag ends the move, and the tracks follow
    pads_selected = select_part()
    followed = left_drag( session, 1, 'one' )
    check_moved( session, [ pads_before, pads_selected ], 'one', 'one Shift+R: the release did not drop the part' )
    session.check( session.pictures_differ( plain, followed, fuzz = 4.0, threshold = 30 ),
                   'one Shift+R: the tracks did not follow the part' )
    session.check_picture( 'followed_board', PART_REGION, fuzz = 4.0, threshold = 300 )
    undo_and_compare( session, before, 'one Shift+R' )

    # Re-route is still on, so this drag starts on the router, and one Shift+R gives it back to the plain move
    pads_selected = select_part()
    left_drag( session, 1, 'handed_back' )
    check_moved( session, [ pads_before, pads_selected ], 'handed_back',
                 'started on the router, handed back: the release did not drop the part' )
    undo_and_compare( session, before, 'started on the router, handed back' )

    # Re-route is off: two Shift+R end in the plain move, three in the router
    pads_selected = select_part()
    left_drag( session, 2, 'twice' )
    check_moved( session, [ pads_before, pads_selected ], 'twice', 'two Shift+R: the release did not drop the part' )
    undo_and_compare( session, before, 'two Shift+R' )

    pads_selected = select_part()
    thrice = left_drag( session, 3, 'thrice' )
    check_moved( session, [ pads_before, pads_selected ], 'thrice', 'three Shift+R: the release did not drop the part' )
    session.check( session.pictures_differ( plain, thrice, fuzz = 4.0, threshold = 30 ),
                   'three Shift+R: the tracks did not follow the part' )
    undo_and_compare( session, before, 'three Shift+R' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_reroute_drag' ) )

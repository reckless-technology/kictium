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

import kicad_ui_harness as harness

HUD_REGION = ( 38, 108, 420, 220 )
BOARD_REGION = ( 36, 205, 984, 600 )
# the board around R16, below the heads-up display, with the tracks the part drags
PART_REGION = ( 200, 330, 520, 300 )
PART_POINT = ( 347, 414 )
# the pointer's path: where the button goes down, a first stretch, a second stretch after Shift+R
FIRST_STRETCH = ( 349, 434 )
SECOND_STRETCH = ( 351, 454 )


def left_drag( session, toggles, name ):
    """
    Press on the part, drag, press Shift+R `toggles` times with the button down, drag on, release. The picture of the
    board after the release is returned.

    The whole gesture is one xdotool process: a pointer moved by a later process while the button is held is not
    delivered to the editor (the button's release is), so a gesture made of separate calls never moves the part.
    """
    command = [ 'xdotool', 'mousemove', str( PART_POINT[0] ), str( PART_POINT[1] ) ]
    session.wait_editor_quiet()

    def stretch( target ):
        start = where[0]

        for step in range( 1, 5 ):
            x = start[0] + ( target[0] - start[0] ) * step // 4
            y = start[1] + ( target[1] - start[1] ) * step // 4
            command.extend( [ 'mousemove', str( x ), str( y ), 'sleep', '0.25' ] )

        where[0] = target

    where = [ PART_POINT ]
    command.extend( [ 'sleep', '0.3', 'mousedown', '1' ] )
    stretch( FIRST_STRETCH )

    for _ in range( toggles ):
        # the other loop takes a moment to start and prime itself before the next motion
        command.extend( [ 'key', '--window', str( session.window_id ), '--clearmodifiers', 'shift+r', 'sleep', '2' ] )
        stretch( ( where[0][0] + 1, where[0][1] ) )
        stretch( where[0] )

    stretch( SECOND_STRETCH )
    command.extend( [ 'sleep', '0.5', 'mouseup', '1' ] )
    session.focus()
    session._run( command, timeout = 120 )
    session.wait_editor_quiet()
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    return session.capture( name + '_dropped_taken', PART_REGION )


def undo_and_compare( session, before, label ):
    session.key( 'ctrl+z' )
    session.key( 'Escape' )  # the part stays selected after an undo, which draws it differently
    session.move( 801, 500 )
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( before, session.capture( 'undone_taken', PART_REGION ) ),
                   '%s: one undo did not put the part and its tracks back' % label )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    before = session.capture( 'before', PART_REGION )

    def select_part():
        session.click( *PART_POINT )
        session.wait_idle( BOARD_REGION )

    # Without Shift+R: a plain left-drag move, the tracks stay
    select_part()
    plain = left_drag( session, 0, 'plain' )
    session.check( session.pictures_differ( before, plain, fuzz = 4.0, threshold = 30 ), 'plain: the drop did not move the part' )
    undo_and_compare( session, before, 'plain' )

    # One Shift+R: the router's drag ends the move, and the tracks follow
    select_part()
    followed = left_drag( session, 1, 'one' )
    session.check( session.pictures_differ( before, followed, fuzz = 4.0, threshold = 30 ),
                   'one Shift+R: the release did not drop the part' )
    session.check( session.pictures_differ( plain, followed, fuzz = 4.0, threshold = 30 ),
                   'one Shift+R: the tracks did not follow the part' )
    session.check_picture( 'followed_board', PART_REGION, fuzz = 4.0, threshold = 300 )
    undo_and_compare( session, before, 'one Shift+R' )

    # Re-route is still on, so this drag starts on the router, and one Shift+R gives it back to the plain move
    select_part()
    handed_back = left_drag( session, 1, 'handed_back' )
    session.check( session.pictures_differ( before, handed_back, fuzz = 4.0, threshold = 30 ),
                   'started on the router, handed back: the release did not drop the part' )
    undo_and_compare( session, before, 'started on the router, handed back' )

    # Re-route is off: two Shift+R end in the plain move, three in the router
    select_part()
    twice = left_drag( session, 2, 'twice' )
    session.check( session.pictures_differ( before, twice, fuzz = 4.0, threshold = 30 ),
                   'two Shift+R: the release did not drop the part' )
    undo_and_compare( session, before, 'two Shift+R' )

    select_part()
    thrice = left_drag( session, 3, 'thrice' )
    session.check( session.pictures_differ( before, thrice, fuzz = 4.0, threshold = 30 ),
                   'three Shift+R: the release did not drop the part' )
    session.check( session.pictures_differ( plain, thrice, fuzz = 4.0, threshold = 30 ),
                   'three Shift+R: the tracks did not follow the part' )
    undo_and_compare( session, before, 'three Shift+R' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_reroute_drag' ) )

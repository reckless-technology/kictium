#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
How a moving part meets the board: R cycles Ignore, Avoid and Push (the heads-up display saying which); in Avoid a part
carried into its neighbor stops where their courtyards touch; in Push the neighbor, and the one beyond it, are pushed
ahead of it, and one undo puts all of them back; a click on a pad takes the part by that pad's center; Ctrl suspends all
snapping and takes the snap line from the display; and Ctrl+E opens the snap toggles, which hold the part still until Esc
closes them.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the heads-up display with its move lines, and the row of it that names the pushing mode (the rest of it holds the
# pointer's position, which a part carried free of the grid does not repeat to the pixel)
HUD_REGION = harness.CanvasTop( 38, 108, 520, 200 )
BOARD_REGION = harness.CanvasTop( 36, 205, 984, 600 )
PUSH_ROW = harness.CanvasTop( 38, 198, 200, 18 )
# the column of resistors R4 (top) to R5 (bottom) at the board's lower left, 3.4 mm apart, and R2 in it
COLUMN_REGION = ( 110, 590, 190, 140 )
R2_POINT = ( 167, 649 )
# R3 and R4 above R2, which R2 is carried up into
ABOVE_REGION = ( 110, 590, 190, 50 )
# R2's left pad, and a click two pixels from its center
R2_PAD_CENTER = ( 137, 649 )
R2_PAD_CLICK = ( 139, 650 )
# R10 at the top of the board, carried to a place where the grid and the pads would pull it, and the snap panel, which
# opens with its corner at the pointer
R10_POINT = ( 325, 262 )
SNAP_POINT = ( 335, 300 )
PANEL_REGION = ( 335, 295, 260, 530 )
# the five rows of that region above the panel, where the part being moved and the pointer's crosshair show: the panel
# freezes the part wherever it had got to, and that depends on which of the last pointer and key events were read first
PANEL_ABOVE = ( 0, 0, 260, 5 )


def carry( session, start, end, steps = 6 ):
    """Move the pointer from start to end in steps, as a hand does, a moment apart."""
    session.carry( start, end, steps, pause = 0.08 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    before = session.capture( 'before', COLUMN_REGION )

    # Pick R2 up and nudge it: pushing is ignored to begin with
    session.key( 'm', 'c' )
    session.click( *R2_POINT )

    # Ctrl is held while R2 is carried to its neighbors, so that no magnet takes it onto R3 before they meet
    session._run( [ 'xdotool', 'keydown', 'ctrl' ] )
    carry( session, R2_POINT, ( R2_POINT[0], R2_POINT[1] - 2 ), steps = 2 )
    ignore_hud = session.capture( 'ignore_hud_taken', HUD_REGION )
    session.check_picture( 'ignore_hud', PUSH_ROW )

    # R cycles to Avoid, then Push, then back to Ignore
    session.key( 'r' )
    session.wait_for_change( HUD_REGION, ignore_hud )
    avoid_hud = session.capture( 'avoid_hud_taken', HUD_REGION )
    session.check_picture( 'avoid_hud', PUSH_ROW )
    session.key( 'r' )
    session.wait_for_change( HUD_REGION, avoid_hud )
    push_hud = session.capture( 'push_hud_taken', HUD_REGION )
    session.check_picture( 'push_hud', PUSH_ROW )
    session.key( 'r' )
    session.wait_for_change( HUD_REGION, push_hud )
    session.check( not session.pictures_differ( ignore_hud, session.capture( 'ignore_again_taken', HUD_REGION ) ),
                   'a third R did not come back to Ignore' )

    # In Avoid, R2 carried up into R3 stops where their courtyards touch, and R3 stays where it is
    session.key( 'r' )
    stopped_at = ( R2_POINT[0], R2_POINT[1] - 2 )
    carry( session, stopped_at, ( R2_POINT[0], R2_POINT[1] - 40 ) )
    avoid = session.capture( 'avoid_above_taken', ABOVE_REGION )
    session.check_picture( 'avoid_column', COLUMN_REGION, fuzz = 4.0, threshold = 300 )
    carry( session, ( R2_POINT[0], R2_POINT[1] - 40 ), ( R2_POINT[0], R2_POINT[1] - 60 ) )
    still = session.capture( 'avoid_further_taken', ABOVE_REGION )
    session.check( not session.pictures_differ( avoid, still, fuzz = 4.0, threshold = 100 ),
                   'in Avoid, carrying R2 further up moved R3 or R4' )

    # In Push, carrying it on pushes R3 and then R4 up ahead of it
    session.key( 'r' )
    carry( session, ( R2_POINT[0], R2_POINT[1] - 60 ), ( R2_POINT[0], R2_POINT[1] - 30 ) )
    carry( session, ( R2_POINT[0], R2_POINT[1] - 30 ), ( R2_POINT[0], R2_POINT[1] - 75 ) )
    pushed = session.capture( 'push_above_taken', ABOVE_REGION )
    session.check( session.pictures_differ( avoid, pushed, fuzz = 4.0, threshold = 100 ),
                   'in Push, carrying R2 up did not move the parts above it' )
    session.check_picture( 'push_column', COLUMN_REGION, fuzz = 4.0, threshold = 300 )

    # A click places all of them, and one undo puts all of them back
    session._run( [ 'xdotool', 'keyup', 'ctrl' ] )
    session.click( R2_POINT[0], R2_POINT[1] - 75 )
    session.wait_idle( BOARD_REGION )
    session.move( 800, 500 )
    placed = session.capture( 'placed', COLUMN_REGION )
    session.check( session.pictures_differ( before, placed ), 'the click did not place anything anywhere new' )

    session.key( 'ctrl+z' )
    session.key( 'Escape' )  # the part stays selected after an undo, which draws it differently
    session.move( 801, 500 )
    session.move( 800, 500 )
    undone = session.capture( 'undone', COLUMN_REGION )
    session.check( not session.pictures_differ( before, undone ), 'one undo did not put every part back' )


    # Move Component taken by a pad grabs the part at that pad's center: the pointer goes there
    session.key( 'Escape' )
    session.key( 'm', 'c' )
    session.click( *R2_PAD_CLICK )
    session.wait_idle( BOARD_REGION )
    center = session.pointer()
    session.check( abs( center[0] - R2_PAD_CENTER[0] ) <= 3 and abs( center[1] - R2_PAD_CENTER[1] ) <= 3
                   and center != R2_PAD_CLICK,
                   'a click on R2\'s pad did not take the part by that pad\'s center (pointer at %s)' % ( center, ) )
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.key( 'Escape' )

    # Ctrl suspends all snapping: the display's snap line goes, and the part follows the pointer off the grid
    session.key( 'm', 'c' )
    session.click( *R10_POINT )

    def settle_at( point ):
        """Arrive at a point and stop there, the way a hand does."""
        session.move( *point )
        time.sleep( 0.3 )
        session.move( point[0] + 1, point[1] )
        session.move( *point )
        # the part follows the pointer a moment behind it on a loaded machine; the panel below opens at the pointer
        # and freezes the part wherever it has got to, so it must have arrived first
        session.wait_idle()

    settle_at( SNAP_POINT )
    snapped = session.capture( 'snapped_hud_taken', HUD_REGION )
    session._run( [ 'xdotool', 'keydown', 'ctrl' ] )

    try:
        settle_at( SNAP_POINT )
        free = session.capture( 'free_hud_taken', HUD_REGION )
    finally:
        session._run( [ 'xdotool', 'keyup', 'ctrl' ] )

    session.check( session.pictures_differ( snapped, free ), 'holding Ctrl did not change the display or the offset' )

    # Ctrl+E opens the snap toggles at the pointer; the part stops following the mouse, and Esc closes them
    before_panel = session.capture( 'before_panel_taken', PANEL_REGION )
    session.key( 'ctrl+e' )
    session.wait_for_change( PANEL_REGION, before_panel )
    session.wait_idle()
    session.check_picture( 'snap_panel', PANEL_REGION, masks = [ PANEL_ABOVE ] )
    opened = session.capture( 'panel_open_taken', HUD_REGION )
    session.move( 400, 330 )
    session.check( not session.pictures_differ( opened, session.capture( 'panel_open_later', HUD_REGION ) ),
                   'the part kept following the mouse while the snap toggles were open' )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )
    session.move( 410, 335 )
    session.move( 400, 330 )
    session.check( session.pictures_differ( opened, session.capture( 'panel_closed_taken', HUD_REGION ) ),
                   'the move did not carry on after the snap toggles were closed' )
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_placement' ) )

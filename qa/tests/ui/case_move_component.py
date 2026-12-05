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
Move Component (M C): the prompt, a click that picks R10 up at the point clicked, the dimmed board and the heads-up
move lines while it moves, X refused on a footprint with its message, a click that places it, one undo that puts it
back; and Esc, which puts it back at once and leaves the command asking for a part, a second Esc ending it.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the heads-up display with its move lines, at the canvas's top left
HUD_REGION = harness.CanvasTop( 38, 108, 390, 220 )
# the display's last row, which reads "Moving Component" while the command waits for a part
PROMPT_ROW = harness.CanvasTop( 38, 197, 200, 20 )
# the board's top left, where R10 sits, and the board at large
PART_REGION = ( 250, 225, 300, 180 )
BOARD_REGION = harness.CanvasTop( 36, 205, 984, 600 )
# the part of it kept as a reference picture: the dimmed board, and R10 beside where it was
DIMMED_REGION = ( 36, 205, 600, 400 )

# The bottom of the heads-up display's lines about the object under the pointer, which reaches into the top left of the
# part's region and names whatever was last under the pointer
HUD_ROWS = [ ( 0, 0, 180, 30 ) ]
# R10, and a point to carry it to
R10_POINT = ( 325, 262 )
CARRIED_TO = ( 380, 330 )


def carry( session ):
    """Move the pointer to CARRIED_TO in steps, as a hand does, a moment apart."""
    session.carry( R10_POINT, CARRIED_TO )


def pick_up_and_carry( session ):
    session.key( 'm', 'c' )
    session.click( *R10_POINT )
    carry( session )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    before = session.capture( 'before', PART_REGION )
    hud_idle = session.capture( 'hud_idle', HUD_REGION )

    # The prompt, in the display and in the status bar
    session.key( 'm', 'c' )
    session.wait_for_change( HUD_REGION, hud_idle )
    session.check_picture( 'prompt_hud', HUD_REGION )
    session.check_picture( 'prompt_status', session.region( 'pcbnew_tool_message' ) )

    # A click picks R10 up where it was clicked: it follows the pointer, which has not moved relative to it
    session.click( *R10_POINT )
    carry( session )
    session.check_picture( 'moving_hud', HUD_REGION )
    session.check_picture( 'moving_board', DIMMED_REGION, fuzz = 4.0, threshold = 300 )

    # X on a footprint does not mirror it: the message says why and where the other side is
    session.key( 'x' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'mirror_refused_hud', HUD_REGION )

    # A click places it, one undo puts it back
    session.click( *CARRIED_TO )
    session.wait_idle( BOARD_REGION )
    session.move( 800, 500 )
    placed = session.capture( 'placed', PART_REGION )
    session.check( session.pictures_differ( before, placed, masks = HUD_ROWS ), 'the click did not place the part anywhere new' )

    session.key( 'ctrl+z' )
    session.key( 'Escape' )  # the part stays selected after an undo, which draws it differently
    session.move( 801, 500 )
    session.move( 800, 500 )
    undone = session.capture( 'undone', PART_REGION )
    session.check( not session.pictures_differ( before, undone, masks = HUD_ROWS ), 'one undo did not put the part back' )

    # Esc puts it back at once and leaves the command asking for a part; a second Esc ends it
    pick_up_and_carry( session )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'rearmed_prompt_row', PROMPT_ROW )
    session.key( 'Escape' )
    session.key( 'Escape' )  # the third clears the selection that is left
    session.move( 801, 500 )
    session.move( 800, 500 )
    escaped = session.capture( 'escaped', PART_REGION )
    session.check( not session.pictures_differ( before, escaped, masks = HUD_ROWS ), 'Esc did not put the part back' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_component' ) )

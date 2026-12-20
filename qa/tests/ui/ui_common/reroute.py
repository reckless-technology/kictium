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
The component re-route cases' geometry on the demo board around R16, and their steps: settle the
pointer, switch re-route with Shift+R, and undo a move and compare.
"""

# the heads-up display with its move lines, at the canvas's top left
HUD_REGION = ( 38, 108, 420, 200 )
# the display's "Moving [Component Re-route : ...]" row, which sits below the push row
REROUTE_ROW = ( 38, 195, 340, 20 )
BOARD_REGION = ( 36, 205, 984, 600 )
# the board around R16, below the heads-up display, where the tracks the part drags are
PART_REGION = ( 200, 330, 520, 300 )
PART_POINT = ( 347, 414 )
CARRIED_TO = ( 358, 419 )

# Ctrl+E's panel opens at the pointer; its Axes box is the third, 78 px right of the pointer and 78 px below it
AXES_BOX = ( CARRIED_TO[0] + 17, CARRIED_TO[1] + 78 )
# a pointer that comes within ten pixels of the pads C4 and P3 along its column and its row
ALIGNED_AT = ( 322, 332 )
STATUS_REGION = 'pcb_tool_message'


def settle_at( session, point ):
    """Wiggle the pointer one step and back, so the move redraws for this position, and wait for the screen."""
    session.wiggle( point )
    session.wait_idle( BOARD_REGION )


def toggle_reroute( session, point, row_when_off = None ):
    """
    Press Shift+R and wait for the display to say the other thing, then settle the pointer at point. The move that
    takes the part back from the router's drag starts a moment after the display's text goes (the drag's rows are taken
    away first), and a pointer move made before it has started is lost, so the part is not snapped to what is under the
    pointer: when going to Off, wait for the plain move's own row (a picture of it, row_when_off) to be shown.
    """
    baseline = session.capture( 'toggle_taken', HUD_REGION )
    session.key( 'shift+r' )
    session.wait_for_change( HUD_REGION, baseline )

    if row_when_off:
        session.wait_for_picture( REROUTE_ROW, row_when_off, 'the plain move to take the part back' )

    settle_at( session, point )


# the pointer's path: where the button goes down, a first stretch, a second stretch after Shift+R
FIRST_STRETCH = ( 349, 434 )
SECOND_STRETCH = ( 351, 454 )


def undo_and_compare( session, before, label ):
    session.key( 'ctrl+z' )
    session.key( 'Escape' )  # the part stays selected after an undo, which draws it differently
    session.move( 801, 500 )
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( before, session.capture( 'undone_taken', PART_REGION ) ),
                   '%s: one undo did not put the part and its tracks back' % label )

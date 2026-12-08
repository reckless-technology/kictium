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

# the heads-up display with its move lines, at the canvas's top left
HUD_REGION = ( 38, 108, 420, 200 )
# the display's "Moving [Component Re-route : ...]" row, which sits below the push row
REROUTE_ROW = ( 38, 195, 340, 20 )
BOARD_REGION = ( 36, 205, 984, 600 )
# the board around R16, below the heads-up display, where the tracks the part drags are
PART_REGION = ( 200, 330, 520, 300 )
PART_POINT = ( 347, 414 )
CARRIED_TO = ( 358, 419 )
CARRIED_FURTHER = ( 362, 421 )
# Ctrl+E's panel opens at the pointer; its Axes box is the third, 78 px right of the pointer and 78 px below it
AXES_BOX = ( CARRIED_TO[0] + 17, CARRIED_TO[1] + 78 )
# a pointer that comes within ten pixels of the pads C4 and P3 along its column and its row
ALIGNED_AT = ( 322, 332 )
STATUS_REGION = 'pcbnew_tool_message'
# WCAG contrast the line must have against the canvas beside it, which is luminance and not hue
MINIMUM_CONTRAST = 4.5


def luminance( rgb ):
    """WCAG relative luminance of an 8-bit ( red, green, blue )."""
    def channel( value ):
        value /= 255.0
        return value / 12.92 if value <= 0.03928 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = ( channel( value ) for value in rgb )
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast( first, second ):
    lighter, darker = sorted( ( luminance( first ), luminance( second ) ), reverse = True )
    return ( lighter + 0.05 ) / ( darker + 0.05 )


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


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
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
        best = max( best, contrast( line, beside ) )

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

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
Jump (J): J C types a designator, Enter moves the pointer to the part without zooming or selecting it (the zoom
readout and the board stay as they were, the Properties panel still says nothing is selected); an empty box opens
Components Placed with its live filter, whose double-click or Enter jumps; J P takes designator-pad; J A goes to the
absolute origin, off the screen here, so the view pans there at the same zoom.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = harness.CanvasTop( 36, 205, 984, 600 )
HUD_REGION = harness.CanvasTop( 38, 108, 390, 150 )
LIST_REGION = ( 640, 270, 330, 480 )
ZOOM_REGION = ( 425, 978, 60, 22 )
PROPERTIES_REGION = ( 1300, 66, 300, 60 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    start = session.pointer()
    board_before = session.capture( 'board_before', BOARD_REGION )
    zoom_before = session.capture( 'zoom_before', ZOOM_REGION )

    # J C, R10, Enter: the pointer goes to the part, the view stays where it was
    session.key( 'j', 'c' )
    harness.wait_for( lambda: session.search_windows( r'^Component Designator$' ), 15, 'the designator box' )
    session.wait_editor_quiet()
    session.key( 'r', '1', '0', refocus = False )
    session.wait_editor_quiet()
    session.key( 'Return', refocus = False )
    harness.wait_for( lambda: session.pointer() != start, 15, 'the pointer to move to the part' )
    session.wait_idle( BOARD_REGION )
    jumped = session.pointer()
    session.check( abs( jumped[0] - 294 ) <= 40 and abs( jumped[1] - 256 ) <= 40,
                   'the pointer is not on R10: %r' % ( jumped, ) )

    board_after = session.capture( 'board_after', BOARD_REGION )
    zoom_after = session.capture( 'zoom_after', ZOOM_REGION )
    session.check( not session.pictures_differ( zoom_before, zoom_after ), 'the zoom readout changed' )
    session.check( not session.pictures_differ( board_before, board_after, fuzz = 4.0, threshold = 400 ),
                   'the view moved or zoomed although R10 was on screen' )
    session.check_picture( 'selected_nothing', PROPERTIES_REGION )

    # J C, empty, Enter: the list; a filter narrows it; Enter jumps to the one chosen
    session.key( 'j', 'c' )
    harness.wait_for( lambda: session.search_windows( r'^Component Designator$' ), 15, 'the designator box' )
    session.wait_editor_quiet()
    session.key( 'Return', refocus = False )
    harness.wait_for( lambda: session.search_windows( r'^Components Placed$' ), 15, 'Components Placed' )
    session.wait_editor_quiet()
    session.key( 'r', '1', refocus = False )
    session.wait_idle( LIST_REGION )
    session.check_picture( 'components_placed', LIST_REGION )
    session.wait_editor_quiet()
    session.key( 'Down', 'Return', refocus = False )
    harness.wait_for( lambda: not session.search_windows( r'^Components Placed$' ), 15, 'the list to close' )

    # The list is hidden when the choice is made; the editor moves the pointer after its dialog has returned, which a
    # starved editor does a moment later, so what says it jumped is the pointer, not the list's window going away
    harness.wait_for( lambda: session.pointer() != jumped, 15, 'the pointer to move to the part chosen in the list' )
    session.wait_idle( BOARD_REGION )

    # J P, U3-1: a pad of U3
    before_pad = session.pointer()
    session.key( 'j', 'p' )
    harness.wait_for( lambda: session.search_windows( r'^Pad$' ), 15, 'the pad box' )
    session.wait_editor_quiet()
    session.key( 'u', '3', 'minus', '1', refocus = False )
    session.wait_editor_quiet()
    session.key( 'Return', refocus = False )
    harness.wait_for( lambda: session.pointer() != before_pad, 15, 'the pointer to move to the pad' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'pad_hud', HUD_REGION )

    # J A: the absolute origin is off the screen, so the view pans there, at the same zoom
    before_origin = session.pointer()
    session.key( 'j', 'a' )
    harness.wait_for( lambda: session.pointer() != before_origin, 15, 'the pointer to move to the origin' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'absolute_origin_hud', HUD_REGION )
    zoom_origin = session.capture( 'zoom_origin', ZOOM_REGION )
    session.check( not session.pictures_differ( zoom_before, zoom_origin ), 'the jump to the origin zoomed' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'jump' ) )

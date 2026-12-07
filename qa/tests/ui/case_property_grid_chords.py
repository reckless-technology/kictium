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
Ctrl+Z works with the focus on the Properties panel's grid itself (#480), not only on its text editor. A footprint is
rotated with Shift+R, then the focus goes to the Properties grid itself (a click on a value opens its editor, one Esc
closes it and leaves the focus on the grid), which binds no undo: Ctrl+Z must reach the editor's tools and undo the
rotation. With the focus in the grid's own editor, a value being edited, Ctrl+Z stays the editor's and the board stays
rotated.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

GRID_ROW_VALUE = ( 1520, 358 )      # the Reference row's value cell of the Properties grid: its text editor takes the focus

# The message line at the board's top left names the selected item, which an undo deselects
MESSAGE_LINE = [ ( 0, 0, 360, 25 ) ]


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    board = session.region( 'pcbnew_board_pours' )

    def board_picture( name ):
        session.wait_idle( board )
        return session.capture( name, board )

    def board_picture_cleared( name ):
        # A click on a clear part of the canvas takes the selection off and gives the canvas the focus back
        session.click( *session.position( 'pcbnew', 'canvas_center' ) )
        return board_picture( name )

    def is_same( first, second ):
        return not session.pictures_differ( first, second, masks = MESSAGE_LINE, threshold = 30 )

    def rotate_footprint():
        session.click( *session.position( 'pcbnew', 'footprint_click' ) )
        session.key( 'shift+r' )
        return board_picture( 'rotated' )

    original = board_picture_cleared( 'original' )

    # The reference: the footprint rotated, and put back by an undo from the canvas
    rotated = rotate_footprint()
    session.check( not is_same( original, rotated ), 'Shift+R changed nothing on the canvas' )
    session.key( 'ctrl+z' )
    session.wait_for_change( board, rotated )
    session.check( is_same( original, board_picture_cleared( 'undone_on_canvas' ) ),
                   'Ctrl+Z from the canvas did not undo the rotation' )

    # Rotated again; a click on the Reference value opens its editor and one Esc closes it, which leaves the focus on the
    # grid itself. Ctrl+Z from there undoes the rotation
    rotated = rotate_footprint()
    session.click( *GRID_ROW_VALUE )
    session.wait_idle( board )
    session.key( 'Escape', refocus = False )
    session.wait_idle( board )
    rotated = board_picture( 'rotated_pointer_away' )
    session.key( 'ctrl+z', refocus = False )
    session.wait_for_change( board, rotated )
    session.check( is_same( original, board_picture_cleared( 'undone_from_grid' ) ),
                   'Ctrl+Z with the focus on the Properties grid did not undo the rotation' )

    # The grid's editor open on a value: Ctrl+Z is the editor's own, and the board stays rotated
    rotated = rotate_footprint()
    session.click( *GRID_ROW_VALUE )
    rotated = board_picture( 'rotated_pointer_away' )
    session.key( 'ctrl+z', refocus = False )
    session.check( is_same( rotated, board_picture( 'editor_undo' ) ), 'Ctrl+Z in the grid editor undid the rotation' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'property_grid_chords' ) )

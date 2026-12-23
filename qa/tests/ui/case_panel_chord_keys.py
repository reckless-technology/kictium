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
Ctrl chords and letters act after a click off the canvas (#480), as in Altium, whose shortcuts work wherever the focus
is in the document window. After a click on a tab of the Appearance panel, Ctrl+Z undoes an alignment and the
E G R sequence aligns again; with the focus on the document's tab, Ctrl+Z undoes it once more. Typed into the Search
panel's text box, a letter stays the box's: Q fills it and does not toggle the units.

The Appearance panel gives the focus back to the canvas after that click (#1032), so its keys are typed on the canvas,
and Ctrl+Z and Ctrl+B are menu accelerators, which act wherever the focus is. The letters that need the frame's own key
handler are in ui_tab_strip_keys (#1054).
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

APPEARANCE_TAB = ( 1100, 145 )    # the Layers tab of the Appearance panel, the one already shown


# The message line at the board's top left names the selected item, which an undo deselects
MESSAGE_LINE = [ ( 0, 0, 360, 25 ) ]


def case( session, arguments ):
    session.start_editor( 'pcb' )
    board = session.region( 'pcb_board_pours' )

    def board_picture( name ):
        session.wait_idle( board )
        return session.capture( name, board )

    def board_picture_cleared( name ):
        # A click on a clear part of the canvas takes the selection off and gives the canvas the focus back
        session.click( *session.position( 'pcb', 'canvas_center' ) )
        return board_picture( name )

    def is_same( first, second ):
        return not session.pictures_differ( first, second, masks = MESSAGE_LINE )

    # From the canvas, where the keys have always worked: the board is selected, aligned left and put back by an undo.
    # That picture is what an undo from anywhere else must give.
    session.click( *session.position( 'pcb', 'footprint_click' ) )
    session.key( 'Escape' )
    session.key( 'ctrl+b' )
    selected = board_picture( 'selected' )
    session.key( 'ctrl+shift+l' )
    session.wait_title( r'\*' )
    aligned = board_picture( 'aligned' )
    session.check( not is_same( selected, aligned ), 'Ctrl+Shift+L changed nothing on the canvas' )
    session.key( 'ctrl+z' )
    session.wait_for_change( board, aligned )
    undone = board_picture_cleared( 'undone_on_canvas' )

    # The same again after a click on a tab of the Appearance panel; the pointer stays over the panel
    session.key( 'ctrl+b' )
    session.key( 'ctrl+shift+l' )
    aligned = board_picture( 'aligned_again' )
    session.click( *APPEARANCE_TAB )
    session.wait_idle( board )
    session.key( 'ctrl+z', refocus = False )
    session.wait_for_change( board, aligned )
    session.check( is_same( undone, board_picture_cleared( 'undone_from_panel' ) ), 'Ctrl+Z from a panel did not undo the alignment' )

    # Ctrl+B from the panel selects the board again, and E G R from it is Align Right
    session.key( 'ctrl+b', refocus = False )
    selected = board_picture( 'selected_from_panel' )
    session.check( not is_same( undone, selected ), 'Ctrl+B from a panel selected nothing' )
    session.key( 'e', 'g', 'r', refocus = False )
    session.wait_for_change( board, selected )
    realigned = board_picture( 'aligned_right_from_panel' )
    session.check( not is_same( selected, realigned ), 'E G R from a panel aligned nothing' )

    # A click on the document's tab, above the canvas, puts the focus on the strip, and Ctrl+Z from there undoes it
    x, y, width, height = session.canvas_rectangle()
    session.click( x + 60, y - session.canvas_shift( 'pcb' ) // 2 )
    session.wait_idle( board )
    session.key( 'ctrl+z', refocus = False )
    session.wait_for_change( board, realigned )
    session.check( is_same( undone, board_picture_cleared( 'undone_from_tab' ) ), 'Ctrl+Z from the document tab did not undo the alignment' )

    # Typing into a text box is the box's: Q, which toggles the units on the canvas, fills the Search box instead
    box = session.region( 'pcb_search_box' )
    units = session.region( 'pcb_units' )
    session.key( 'shift+F12' )
    session.wait_idle( box )
    session.click( *session.position( 'pcb', 'search_box' ) )
    empty = session.capture( 'box_empty', box )
    before_units = session.capture( 'units_before', units )
    session.key( 'q', refocus = False )
    session.wait_for_change( box, empty )
    session.check( not session.pictures_differ( before_units, session.capture( 'units_after', units ) ),
                   'Q typed into the search box toggled the units' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'panel_chord_keys' ) )

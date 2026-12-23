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
Tab and Shift+Tab in the Properties panel (#917, route E1), pinned as main has them today. With a footprint selected in
the PCB editor and the Properties grid's own editor open on its Reference row, Tab moves the selection to the next
editable property and Shift+Tab back to the one before, committing an edit on the way (`PROPERTIES_PANEL::stepRow`);
the grid hard-codes Tab to leave the grid, so without the panel's claim on the key it would never step. The key goes to
the panel, not to the canvas or the document tabs: the board is not changed (the title stays unmodified) and the grid
keeps the focus, so a second Tab steps on again.

The rows are compared by their pixels between captures of this run (the selected row is drawn differently): Tab gives
a picture that differs from the first, a second Tab one that differs from both, and Shift+Tab twice gives the first
again. The picture after one Tab is also a reference.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The Reference row's value cell of the Properties grid: a click there opens its text editor, which takes the focus
GRID_ROW_VALUE = ( 1520, 358 )

# The grid's first rows, where the selected row and the open editor are drawn
GRID_ROWS = ( 1300, 330, 300, 200 )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    def rows( name ):
        session.wait_input_handled()
        return session.capture( name, GRID_ROWS )

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    # The footprint selected, then a click on a value: the grid's editor is open on that row. The pointer moves off the
    # grid so that no row is drawn as hovered
    session.click( *session.position( 'pcb', 'footprint_click' ) )
    session.wait_idle()
    session.click( *GRID_ROW_VALUE )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    first = rows( 'first_row' )

    # Tab steps to the next editable property
    session.key( 'Tab', refocus = False )
    session.wait_for_change( GRID_ROWS, first )
    second = rows( 'tab_once' )
    session.check_picture( 'tab_once_picture', GRID_ROWS )

    # and again, so the grid kept the focus and the key was not left to the toolkit's focus traversal
    session.key( 'Tab', refocus = False )
    session.wait_for_change( GRID_ROWS, second )
    third = rows( 'tab_twice' )
    session.check( session.pictures_differ( first, third ), 'two Tabs came back to the first row' )

    # Shift+Tab steps back, to the row before each time
    session.key( 'shift+Tab', refocus = False )
    session.wait_for_change( GRID_ROWS, third )
    session.check( is_same( second, rows( 'shift_tab_once' ) ), 'Shift+Tab did not return to the second row' )
    session.key( 'shift+Tab', refocus = False )
    session.wait_for_change( GRID_ROWS, second )
    session.check( is_same( first, rows( 'shift_tab_twice' ) ), 'Shift+Tab twice did not return to the first row' )

    # The stepping changed nothing on the board
    session.check( '*' not in session.window_title(), 'Tab in the Properties panel modified the board' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'properties_tab' ) )

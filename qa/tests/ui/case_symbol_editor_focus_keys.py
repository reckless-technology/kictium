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
What the keys do in the symbol editor with the focus in the SCH Library panel (#1027, for #917 route B6). The key router
decides, as in the board and schematic editors. With the demo's 74LS125 open:

- With the focus in the mask box, the keys are the box's: Ctrl+A selects its text and selects nothing on the canvas,
  and Q replaces that text instead of toggling the units.
- With the focus on the symbol list, Q reaches Toggle Units (the status bar changes) and Ctrl+A the editor's Select All
  (the Properties panel's heading changes): both are menu accelerators. The list keeps the keys that move in it: Left
  does not move the editor's cursor (the status bar's coordinates do not change), and Down chooses the next symbol. Left
  is the key that pins the route: until #917 the editor bound the tool dispatcher to its own frame, which took it.

The pointer rests off the canvas while the keys are typed: the canvas takes the focus from a list when the pointer
enters it (#1032).

The box comes first, while nothing is selected on the canvas, so that a chord that reached the canvas would show; the
list then shows that the same two keys do change what the case watches. The state is compared between captures of this
run: there is no reference picture. The footprint editor's case is ui_footprint_editor_focus_keys.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import POINTER_REST, open_symbol_editor

# The Properties panel's heading (what is selected), and the status bar's coordinates, grid and units, which Q changes
HEADING = ( 1300, 66, 300, 44 )
STATUS = ( 700, 976, 600, 24 )

# In the SCH Library panel: the mask box, its text, the "..." button that sets the mask back to "*", and 74LS125's row
MASK_BOX = ( 110, 684 )
MASK_TEXT = ( 6, 672, 180, 30 )
MASK_RESET = ( 238, 687 )
SYMBOL_ROW = ( 60, 770 )

# That row and the next in the symbol list
LIST_ROWS = ( 0, 758, 252, 50 )


def case( session, arguments ):
    open_symbol_editor( session )

    def settled( name, region ):
        session.wait_input_handled()
        return session.capture( name, region )

    def click_and_rest( point ):
        session.click( *point )
        session.move( *POINTER_REST )
        session.wait_idle()

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    # The focus in the mask box. End takes away any selection the click made, so the highlight of Ctrl+A shows
    click_and_rest( MASK_BOX )
    session.key( 'End', refocus = False )
    text = settled( 'mask_text', MASK_TEXT )
    heading = settled( 'heading_before_box', HEADING )
    status = settled( 'status_before_box', STATUS )

    session.key( 'ctrl+a', refocus = False )
    session.wait_for_change( MASK_TEXT, text )
    session.check( is_same( heading, settled( 'heading_after_box_ctrl_a', HEADING ) ),
                   'Ctrl+A in the mask box selected the symbol\'s objects' )
    highlighted = settled( 'mask_selected', MASK_TEXT )

    session.key( 'q', refocus = False )
    session.wait_for_change( MASK_TEXT, highlighted )
    session.check( is_same( status, settled( 'status_after_box_letter', STATUS ) ),
                   'Q typed in the mask box toggled the units' )

    # The focus on the list. The first click may open the symbol from its library, which moves the focus to the canvas;
    # the row is then the open symbol's, and the second click only gives the list the focus
    click_and_rest( MASK_RESET )
    click_and_rest( SYMBOL_ROW )
    click_and_rest( SYMBOL_ROW )
    status = settled( 'status_before_list', STATUS )

    # A letter reaches the editor's tool: Q toggles the units
    session.key( 'q', refocus = False )
    session.wait_for_change( STATUS, status )

    # A Ctrl chord reaches the editor's tool: Ctrl+A selects everything in the symbol
    heading = settled( 'heading_before_list_ctrl_a', HEADING )
    session.key( 'ctrl+a', refocus = False )
    session.wait_for_change( HEADING, heading )

    # Left and Down, which are in no menu, are the list's: the cursor stays, and Down chooses the next symbol. Down
    # comes last: its change also shows that the list still had the focus after Left
    status = settled( 'status_before_left', STATUS )
    rows = settled( 'rows_before_down', LIST_ROWS )
    session.key( 'Left', refocus = False )
    session.check( is_same( status, settled( 'status_after_left', STATUS ) ),
                   'Left on the symbol list moved the cursor' )
    session.key( 'Down', refocus = False )
    session.wait_for_change( LIST_ROWS, rows )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_editor_focus_keys' ) )

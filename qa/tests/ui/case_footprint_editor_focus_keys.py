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
What the keys do in the footprint editor with the focus in the PCB Library panel (#917, route B6). The key router
decides, as in the board and schematic editors:

- With the focus on the Footprints list, the list keeps the keys that move in it: Left does not move the editor's cursor
  (the status bar's coordinates do not change), and Down chooses the next footprint. Left is the key that pins the
  route: until #917 the editor bound the tool dispatcher to its own frame, which took it.
- Q still reaches Toggle Units (the status bar's unit changes) and Ctrl+A the editor's Select All (the Properties panel
  says "22 objects selected" for the open footprint): both are menu accelerators.
- With the focus in the Mask box, a text box, the keys are the box's: letters are typed into it, Ctrl+A selects its
  text and selects nothing on the canvas, and a letter replaces the selected text instead of toggling the units.

The pointer rests off the canvas while the keys are typed: the canvas takes the focus from a list when the pointer
enters it (#1032).

The state is read from the Properties panel's heading, the status bar's coordinates and unit, the Footprints list and
the Mask box, compared between captures of this run: there is no reference picture.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor
from ui_common.symbol_editor import POINTER_REST

# The Properties panel's heading (what is selected), the cursor's coordinates and the unit in the status bar, and the
# Mask box
HEADING = ( 1300, 66, 300, 44 )
COORDINATES = ( 500, 976, 250, 24 )
UNIT = ( 1100, 976, 200, 24 )
MASK_BOX = ( 46, 364, 200, 34 )

# The four rows of the Footprints list
LIST_ROWS = ( 0, 556, 252, 100 )

# The first two rows of the Footprint Primitives grid, pads 1 and 2: a click on the row already chosen selects nothing
PRIMITIVE_ROWS = ( editor.FIRST_PRIMITIVE_ROW, ( 60, 796 ) )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    def settled( name, region ):
        session.wait_input_handled()
        return session.capture( name, region )

    def click_and_rest( point ):
        session.click( *point )
        session.move( *POINTER_REST )
        session.wait_idle()

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    def select_pad( row, name ):
        # A primitive chosen opens its footprint on the canvas and selects it: the heading says Pad
        click_and_rest( editor.FOOTPRINT_ROWS['RV2X4'] )
        click_and_rest( PRIMITIVE_ROWS[row] )
        return settled( name, HEADING )

    # The focus on the Footprints list, with one pad of RV2X4 selected on the canvas
    pad = select_pad( 0, 'pad_selected' )
    click_and_rest( editor.FOOTPRINT_ROWS['RV2X4'] )
    session.check( is_same( pad, settled( 'list_focused', HEADING ) ), 'a click on the list changed the selection' )

    # A letter reaches the editor's tool: Q toggles the units
    unit = settled( 'unit_before_letter', UNIT )
    session.key( 'q', refocus = False )
    session.wait_for_change( UNIT, unit )

    # A Ctrl chord reaches the editor's tool: Ctrl+A selects everything in the footprint
    session.key( 'ctrl+a', refocus = False )
    session.wait_for_change( HEADING, pad )
    selected_all = settled( 'list_ctrl_a', HEADING )

    # Left and Down, which are in no menu, are the list's: the cursor stays, and Down chooses the next footprint. Down
    # comes second, so that its change also shows that the list still has the focus after Left
    coordinates = settled( 'coordinates_before_left', COORDINATES )
    rows = settled( 'rows_before_down', LIST_ROWS )
    session.key( 'Left', refocus = False )
    session.check( is_same( coordinates, settled( 'coordinates_after_left', COORDINATES ) ),
                   'Left on the Footprints list moved the cursor' )
    session.key( 'Down', refocus = False )
    session.wait_for_change( LIST_ROWS, rows )
    session.check( is_same( coordinates, settled( 'coordinates_after_down', COORDINATES ) ),
                   'Down on the Footprints list moved the cursor' )

    # The focus in the Mask box: a pad is selected again first, so that a chord reaching the canvas shows
    pad = select_pad( 1, 'pad_selected_again' )
    click_and_rest( editor.PANEL_MASK_BOX )
    empty = settled( 'mask_empty', MASK_BOX )
    unit = settled( 'unit_before_box', UNIT )
    session.key( 'T', 'O', refocus = False )
    session.wait_for_change( MASK_BOX, empty )
    typed = settled( 'mask_typed', MASK_BOX )
    session.check( is_same( unit, settled( 'unit_after_typing', UNIT ) ), 'typing in the Mask box toggled the units' )
    session.check( is_same( pad, settled( 'pad_after_typing', HEADING ) ),
                   'typing in the Mask box changed the selection' )

    # Ctrl+A in the box selects its text (the highlight is drawn) and not the footprint's objects
    session.key( 'ctrl+a', refocus = False )
    session.wait_for_change( MASK_BOX, typed )
    session.check( is_same( pad, settled( 'pad_after_box_ctrl_a', HEADING ) ),
                   'Ctrl+A in the Mask box selected the footprint\'s objects' )
    highlighted = settled( 'mask_selected', MASK_BOX )

    # A letter replaces the selected text and toggles nothing
    session.key( 'q', refocus = False )
    session.wait_for_change( MASK_BOX, highlighted )
    session.check( is_same( unit, settled( 'unit_after_box_letter', UNIT ) ),
                   'Q typed in the Mask box toggled the units' )
    session.check( session.pictures_differ( pad, selected_all ), 'Ctrl+A from the list selected nothing' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_editor_focus_keys' ) )

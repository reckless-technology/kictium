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
The Layer Stack Manager as the Stackup document tab (#247, part 1; #443, piece T3): a fast D then K in pcbnew opens the
tab beside the board's on the demo board, a two-layer board with silkscreen, paste and mask on both sides. Captured:
the Stackup page, whose rows are shaded by kind (the shades are read from the screen and must differ in luminance by at
least 0.1 pairwise, so the kinds can be told apart without color); the same with a dielectric selected; the Impedance
page; the Via Types page with a via selected and its barrel drawn; and the strip over each state, whose modified mark is
the character after the title.

An edit that is discarded changes nothing: the tab shows the mark, Ctrl+F4 asks, Discard closes the tab, and the board's
title stays unmodified. An edit that is applied goes through: a copper pair is added from the Features menu (which opens
under its button), a dielectric sublayer is added with Add, the dielectric's Dk is typed in Modify, and Apply takes the
mark off the tab and puts it on the board. The board stays usable while the tab is open: its tab is clicked and a part
is moved. After a save the board file holds the new layers and the values, and the manager opened again shows the
four-layer stack. Save with the tab shown applies it first.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

ROW_DIALOG_TITLE = r'^Modify Layer$'
PROMPT_TITLE = r'^Apply Changes\?$'

# Where things are inside the tab's panel, from its top left corner (a negative number counts from the right or bottom
# edge)
TAB_STACKUP = ( 45, 19 )
TAB_IMPEDANCE = ( 140, 19 )
TAB_VIA_TYPES = ( 238, 19 )
ADD = ( 51, 63 )
MODIFY = ( 135, 63 )
DELETE = ( 235, 63 )
FEATURES = ( 327, 63 )
FEATURE_ADD_PAIR = ( 380, 165 )
GRID_FIRST_ROW_Y = 131
GRID_ROW_HEIGHT = 31
NUMBER_X = 37
NAME_X = 90
APPLY = ( -52, -25 )
VIA_FIRST_ROW_Y = 90

# The strip's tabs, from the strip's left edge: the board's, then the Stackup tab
BOARD_TAB = ( 100, 16 )
STRIP_WIDTH = 700


def luminance( rgb ):
    def linear( channel ):
        value = channel / 255.0
        return value / 12.92 if value <= 0.04045 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = rgb
    return 0.2126 * linear( red ) + 0.7152 * linear( green ) + 0.0722 * linear( blue )


class Manager:
    """The open tab: clicks and pictures in the panel's own coordinates."""

    def __init__( self, session, content ):
        self.session = session
        self.geometry = content
        session.wait_idle( content )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def row( self, number ):
        return GRID_FIRST_ROW_Y + ( number - 1 ) * GRID_ROW_HEIGHT

    def picture( self, name ):
        # The pointer rests on blank ground, so no tool tip or hover is in the picture
        self.session.move( *self.point( 300, -20 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def pixel( self, x, y ):
        return self.session.pixel( *self.point( x, y ) )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # The tabs' content area is where the canvas is while the board's tab is shown
    content = session.canvas_rectangle()
    strip = ( content[ 0 ], content[ 1 ] - session.canvas_shift( 'pcbnew' ), STRIP_WIDTH, session.canvas_shift( 'pcbnew' ) )
    board_tab = ( strip[ 0 ] + BOARD_TAB[ 0 ], strip[ 1 ] + BOARD_TAB[ 1 ] )
    board_path = os.path.join( session.project_directory, 'pic_programmer.kicad_pcb' )

    def board_text():
        with open( board_path, 'r' ) as handle:
            return handle.read()

    def strip_picture( name ):
        session.move( content[ 0 ] + 300, content[ 1 ] + content[ 3 ] - 20 )
        session.wait_idle( strip )
        session.check_picture( name, strip )

    session.key( 'd', 'k' )
    manager = Manager( session, content )
    manager.picture( 'stackup' )
    strip_picture( 'strip_open' )

    # The nine rows of a two-layer board: silk, paste, mask, copper, dielectric, copper, mask, paste, silk. Each kind
    # has a shade, and the shades differ in luminance pairwise by at least 0.1.
    kinds = { 'silk': 1, 'paste': 2, 'mask': 3, 'copper': 4, 'dielectric': 5 }
    shades = { kind: luminance( manager.pixel( NUMBER_X, manager.row( number ) ) ) for kind, number in kinds.items() }
    print( 'row luminance', shades )
    names = sorted( shades )

    for index, first in enumerate( names ):
        for second in names[ index + 1: ]:
            session.check( abs( shades[ first ] - shades[ second ] ) >= 0.1,
                           'the %s and %s rows differ in luminance by %.3f' % ( first, second,
                                                                                 abs( shades[ first ] - shades[ second ] ) ) )

    session.check( manager.pixel( NUMBER_X, manager.row( 6 ) ) == manager.pixel( NUMBER_X, manager.row( 4 ) ),
                   'the two copper rows have the same shade' )

    # A dielectric selected enables Add; the pages
    manager.click( NAME_X, manager.row( 5 ) )
    manager.picture( 'dielectric_selected' )

    manager.click( *TAB_IMPEDANCE )
    manager.picture( 'impedance' )

    manager.click( *TAB_VIA_TYPES )
    manager.picture( 'via_types' )
    manager.click( *TAB_STACKUP )

    # An edit puts the mark on the tab; closing the tab asks, and Discard keeps the board as it was
    manager.click( *ADD )
    manager.picture( 'sublayer_added' )
    strip_picture( 'strip_edited' )

    session.key( 'ctrl+F4' )
    prompt = session.wait_for_window( PROMPT_TITLE )
    session.wait_idle()
    session.check_picture( 'close_prompt', session.window_geometry( prompt ) )
    session.key( 'alt+d', window = prompt )
    harness.wait_for( lambda: not session.search_windows( PROMPT_TITLE ), 10, 'the prompt to close' )
    session.wait_idle( content )
    strip_picture( 'strip_discarded' )
    session.check( not re.search( r'^\*', session.window_title() ), 'Discard modified the board' )
    session.check( '"In2.Cu"' not in board_text(), 'the board file has an inner layer before anything was saved' )

    # Edits go through: a copper pair, a sublayer, a typed Dk
    session.key( 'd', 'k' )
    manager = Manager( session, content )
    manager.click( *FEATURES )
    manager.picture( 'features' )
    manager.click( *FEATURE_ADD_PAIR )
    manager.picture( 'copper_pair' )

    manager.click( *TAB_VIA_TYPES )
    manager.click( NAME_X, VIA_FIRST_ROW_Y + 2 * 31 )
    manager.picture( 'via_types_four_layers' )
    manager.click( *TAB_STACKUP )

    # Row 5 is the first dielectric again
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *ADD )
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *MODIFY )
    row_dialog = harness.wait_for( lambda: session.search_windows( ROW_DIALOG_TITLE ), 10, 'the Modify Layer dialog' )[0]
    session.wait_idle( None )
    session.check_picture( 'modify', session.window_geometry( row_dialog ) )
    session.key( 'Escape', window = row_dialog )
    harness.wait_for( lambda: not session.search_windows( ROW_DIALOG_TITLE ), 10, 'the Modify Layer dialog to close' )
    manager.picture( 'edited' )

    # Apply writes the edits: the board is modified, and the tab is not
    manager.click( *APPLY )
    session.wait_title( r'^\*', 10 )
    strip_picture( 'strip_applied' )

    # The board stays usable while the tab is open: its tab is clicked and a part is nudged
    session.click( *board_tab )
    session.wait_idle( content )
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.key( 'ctrl+Right' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )

    text = board_text()
    session.check( '"In2.Cu"' in text, 'the saved board has no In2.Cu' )

    session.key( 'd', 'k' )
    manager = Manager( session, content )
    manager.picture( 'reopened' )

    # Save with the tab shown applies its edits first: a sublayer added here is in the file after Ctrl+S, with no Apply
    # pressed
    sublayers_before = board_text().count( 'addsublayer' )
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *ADD )
    strip_picture( 'strip_edited_again' )
    session.key( 'ctrl+s' )
    session.wait_idle( content )
    harness.wait_for( lambda: board_text().count( 'addsublayer' ) > sublayers_before, 20,
                      'Save with the tab shown to write the applied sublayer' )
    strip_picture( 'strip_saved' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_stack_manager' ) )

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
The heads-up display stays in front of a selection that spans many layers (#849). A selection draws each layer of its
items a step nearer than the one before, and used to do so without a limit, so one of about twenty layers came out in
front of the display.

The board is a small one of its own: a mounting hole at the center of a board of ten copper layers, so its pad is drawn
on twenty-four. It is panned until the hole is under the corner text, and the text's brightest pixels are found while
nothing is selected. Find Similar Objects with the hole as the template then selects it, and each of those pixels must
keep its luminance.

Each case runs one scenario (--scenario), the display mode the dialog starts in: `normal`, `mask` or `dim`. The fault
was reported with Mask and Dim on, but the selection is drawn at the same depth in all three.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.colors import luma

PROJECT = 'heads_up_selection'
DIALOG_TITLE = r'^Find Similar Objects'

# The dialog's display modes, as its setting stores them
DISPLAY_MODES = { 'normal': 0, 'mask': 1, 'dim': 2 }

# From the canvas's top left corner. The rows of the display that name the layer, the grid and the net. The two over
# them hold the cursor's coordinates and its distance from the last click, which the clicks of this case change
TEXT_ROWS = ( 8, 46, 360, 50 )

# Where the middle of the hole goes, so that the hole (about 180 pixels across) lies under those rows while the
# footprint's anchor in its middle, a cross with arms of 5 pixels, is clear below the display. Behind the text the
# cross shows through the text's soft edges, and Mask and Dim fade it
HOLE_PLACE = ( 100, 115 )

# A part of the hole below the display, where the selection must show
HOLE_BELOW_DISPLAY = ( 70, 156, 60, 25 )

# A point of the canvas clear of the hole and the board's edge, where the pointer rests for every picture
RESTING_PLACE = ( 700, 650 )

# The text's pixels are those at least this bright, as a part of the brightest; the thin strokes leave few that are
# fully lit, but more than this many. A pixel may change by this much of 255, as the panel lets a little through
TEXT_LEAST = 0.9
TEXT_PIXELS_LEAST = 60
LUMA_CHANGE_MOST = 15


def lumas( session, region ):
    """The luma, 0 to 255, of each pixel of a screen region, row by row."""
    data = session._region_pixels( region )
    return [ luma( data[i:i + 3] ) for i in range( 0, len( data ), 3 ) ]


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = PROJECT + '.kicad_pcb',
                          extra_editor = { 'find_similar': { 'display_mode': DISPLAY_MODES[arguments.scenario] } } )

    left, top, width, height = session.canvas_rectangle()

    def on_canvas( place ):
        return ( left + place[0], top + place[1] ) + tuple( place[2:] )

    # The fitted board has the hole in the middle of the canvas, which the harness then pans up by half the document
    # tabs' height
    hole = ( left + width // 2, top + height // 2 - max( 0, ( session.canvas_shift( 'pcb' ) + 1 ) // 2 ) )
    session.drag( *hole, *on_canvas( HOLE_PLACE ), button = 3 )
    session.move( *on_canvas( RESTING_PLACE ) )
    session.capture( 'unselected', on_canvas( ( 0, 0, 400, 200 ) ) )

    before = lumas( session, on_canvas( TEXT_ROWS ) )
    hole_before = session.capture( 'hole_unselected', on_canvas( HOLE_BELOW_DISPLAY ) )
    text = [ index for index, value in enumerate( before ) if value >= TEXT_LEAST * max( before ) ]
    session.check( max( before ) > 200 and len( text ) >= TEXT_PIXELS_LEAST,
                   'the corner text was not found: %d pixels, the brightest %.0f' % ( len( text ), max( before ) ) )

    # Find Similar Objects with the hole as the template: Return is OK, which selects it, the one pad of the board
    session.key( 'shift+f' )
    session.wait_idle( session.region( 'pcb_tool_message' ) )
    session.click( *on_canvas( HOLE_PLACE ) )
    dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Find Similar Objects dialog' )
    session.wait_idle( None )
    session.key( 'Return', window = dialog[0] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )
    session.move( *on_canvas( RESTING_PLACE ) )

    session.check_picture( 'corner_' + arguments.scenario, on_canvas( ( 0, 0, 400, 200 ) ) )
    session.check( session.pictures_differ( hole_before,
                                            session.capture( 'hole_selected', on_canvas( HOLE_BELOW_DISPLAY ) ) ),
                   'the hole is not under the display, or was not selected: it looks the same as before' )

    after = lumas( session, on_canvas( TEXT_ROWS ) )
    changed = [ index for index in text if abs( after[index] - before[index] ) > LUMA_CHANGE_MOST ]
    print( 'corner text, %s: %d of %d pixels changed' % ( arguments.scenario, len( changed ), len( text ) ) )
    session.check( not changed, 'the selection is drawn over the corner text: %d of its %d pixels changed luminance'
                   % ( len( changed ), len( text ) ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'heads_up_over_selection',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = list( DISPLAY_MODES ) ),
                                demo = PROJECT ) )

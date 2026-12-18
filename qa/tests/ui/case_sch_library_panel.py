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
The symbol editor's SCH Library panel (#303, piece 2) and its origin lines (piece 3). Ctrl+Shift+E on op-amp U2A in the
schematic editor opens its library symbol (74LS125) in the symbol editor, with the SCH Library panel under the library
tree listing the demo's library, 74LS125 chosen. Captured: the left column (the tree and the panel), and the canvas
around the symbol, where the origin is two thin lines across the whole canvas. V K S hides the panel and shows it again.
Then the panel's follow-ups (piece 5): the mask "bc*" keeps BC237 and BC307 (case ignored), and the Design Item ID
header, which the list starts sorted up by, sorts them down and then up again, its arrow showing which. The arrow is
measured on the screen (#745): it must stand at 3:1 or more against the header plate, the floor for a drawn shape, and
stand clear of the title's last letter.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor

# The library tree and the SCH Library panel share the left column of the 1600 x 1000 window, under the toolbar and
# down to the message panel, which describes the symbol on the canvas rather than the panel and so is left out
LEFT_COLUMN = ( 0, 72, 262, 865 )

# The middle of the canvas, where the zoomed-to-fit symbol is drawn across its origin: from here to a margin above the
# canvas's bottom edge, which the Editor pane under the canvas sets
CANVAS_MIDDLE_LEFT, CANVAS_MIDDLE_TOP, CANVAS_MIDDLE_WIDTH = 400, 200, 800
CANVAS_MARGIN = 10


# The mask box and the Design Item ID header in the panel, in the window's coordinates
MASK_BOX = ( 110, 684 )
NAME_HEADER = ( 60, 721 )

# The Design Item ID header cell, in the window's coordinates: its rows, and the columns of the title and of the room to
# its right where the sort arrow is drawn (the title ends near x = 105)
HEADER_ROWS = ( 712, 731 )
TITLE_COLUMNS = ( 8, 108 )
ARROW_COLUMNS = ( 108, 138 )

# The least contrast of a drawn shape against what it is drawn on (WCAG 1.4.11), and the least gap, in pixels, between
# the title's last letter and the arrow
MINIMUM_ARROW_CONTRAST = 3.0
MINIMUM_ARROW_GAP = 4


def relative_luminance( color ):
    """The WCAG relative luminance of an ( red, green, blue ), 0 to 1."""
    def linear( channel ):
        value = channel / 255
        return value / 12.92 if value <= 0.03928 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = color
    return 0.2126 * linear( red ) + 0.7152 * linear( green ) + 0.0722 * linear( blue )


def contrast_ratio( first, second ):
    """The WCAG contrast ratio of two colors, 1 to 21: judged by luminance, never by hue."""
    high, low = sorted( ( relative_luminance( first ), relative_luminance( second ) ), reverse = True )
    return ( high + 0.05 ) / ( low + 0.05 )


def header_pixels( session ):
    """The pixels of the Design Item ID header cell as {( x, y ): ( red, green, blue )}, in window coordinates."""
    left, right = TITLE_COLUMNS[0], ARROW_COLUMNS[1]
    top, bottom = HEADER_ROWS
    crop = '%dx%d+%d+%d' % ( right - left, bottom - top, left, top )
    command = [ 'import', '-window', 'root', '-crop', crop, '+repage', '-depth', '8', 'txt:-' ]
    text = session._run( command ).stdout.decode()
    pixels = {}

    for match in re.finditer( r'^(\d+),(\d+): \( *(\d+), *(\d+), *(\d+)', text, re.MULTILINE ):
        x, y, red, green, blue = ( int( value ) for value in match.groups() )
        pixels[( left + x, top + y )] = ( red, green, blue )

    return pixels


def check_sort_arrow( session, is_ascending ):
    """
    Measure the header's sort arrow: the plate is the most common color of the cell, the arrow is what differs from it
    to the right of the title, and its best pixel (the arrow's full coverage, in the row of its base) must stand 3:1
    from the plate. The arrow's base is at the bottom for an up arrow and at the top for a down one, and a gap of plate
    color keeps it off the title's last letter. Prints the measured ratio and the gap.
    """
    pixels = header_pixels( session )
    colors = list( pixels.values() )
    plate = max( set( colors ), key = colors.count )

    def differs( color ):
        return max( abs( color[index] - plate[index] ) for index in range( 3 ) ) > 8

    arrow = { position: color for position, color in pixels.items()
              if position[0] >= ARROW_COLUMNS[0] and differs( color ) }
    title_columns = [ position[0] for position, color in pixels.items()
                      if position[0] < ARROW_COLUMNS[0] and differs( color ) ]

    if not arrow:
        raise harness.CaseFailure( 'no sort arrow is drawn to the right of the title of the Design Item ID header' )

    best = max( arrow.values(), key = relative_luminance )
    ratio = contrast_ratio( best, plate )
    gap = min( x for x, y in arrow ) - max( title_columns ) - 1
    rows = sorted( { y for x, y in arrow } )
    weight = { y: sum( 1 for ( x, row ) in arrow if row == y ) for y in rows }
    is_pointing_up = weight[rows[-1]] > weight[rows[0]]

    print( 'sort arrow (%s): %.2f:1 against the header plate %s, %d px clear of the title, %d rows tall'
           % ( 'up' if is_ascending else 'down', ratio, plate, gap, len( rows ) ) )

    if ratio < MINIMUM_ARROW_CONTRAST:
        raise harness.CaseFailure( 'the sort arrow measures %.2f:1 against the header, under %.1f:1'
                                   % ( ratio, MINIMUM_ARROW_CONTRAST ) )

    if gap < MINIMUM_ARROW_GAP:
        raise harness.CaseFailure( 'the sort arrow is %d px from the title, under %d px' % ( gap, MINIMUM_ARROW_GAP ) )

    if is_pointing_up != is_ascending:
        raise harness.CaseFailure( 'the sort arrow points %s, but the list is sorted %s'
                                   % ( 'up' if is_pointing_up else 'down', 'up' if is_ascending else 'down' ) )


def canvas_middle( session ):
    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    bottom = canvas_y + canvas_height - CANVAS_MARGIN

    return ( CANVAS_MIDDLE_LEFT, CANVAS_MIDDLE_TOP, CANVAS_MIDDLE_WIDTH, bottom - CANVAS_MIDDLE_TOP )


def case( session, arguments ):
    open_symbol_editor( session )

    # The panel fills in once the editor has loaded the symbol and gone back to its event loop
    session.wait_idle()
    check_sort_arrow( session, True )
    session.check_picture( 'left_column', LEFT_COLUMN )

    # The editor zooms the symbol to fit as it opens it; the pointer goes where its crosshair is not in the picture
    session.move( 1500, 950 )
    session.wait_idle()
    session.check_picture( 'origin', canvas_middle( session ) )

    # View > Panels > SCH Library hides the panel, and again shows it as it was
    shown = session.capture( 'left_column_shown', LEFT_COLUMN )
    session.key( 'v', 'k', 's' )
    session.wait_for_change( LEFT_COLUMN, shown )
    session.check_picture( 'left_column_hidden', LEFT_COLUMN )

    hidden = session.capture( 'left_column_hidden_again', LEFT_COLUMN )
    session.key( 'v', 'k', 's' )
    session.wait_for_change( LEFT_COLUMN, hidden )
    session.check_picture( 'left_column', LEFT_COLUMN )

    # The mask: typed over the "*" in its box and applied with Return, it keeps only the names it matches
    unmasked = session.capture( 'left_column_unmasked', LEFT_COLUMN )
    session.click( *MASK_BOX )
    session.wait_idle( None )
    session.key( 'ctrl+a', 'b', 'c', 'asterisk', 'Return', refocus = False )
    session.wait_for_change( LEFT_COLUMN, unmasked )
    session.wait_idle( None )
    session.check_picture( 'left_column_masked', LEFT_COLUMN )

    # The list starts sorted up by name, so the header's first click sorts it down and the second up again
    for name, is_ascending in ( ( 'sorted_down', False ), ( 'sorted_up', True ) ):
        before = session.capture( 'left_column_before_' + name, LEFT_COLUMN )
        session.click( *NAME_HEADER )
        session.wait_for_change( LEFT_COLUMN, before )
        session.wait_idle( None )
        check_sort_arrow( session, is_ascending )
        session.check_picture( 'left_column_' + name, LEFT_COLUMN )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_library_panel' ) )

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
The symbol editor's Editor pane with a footprint (#303). The case gives the demo's 74LS125 the footprint TO-92 of the
project's own footprint library ("footprints") in its copy of the demo, then opens U2A's library symbol in the symbol
editor as ui_symbol_models_panel does. Captured: the pane with the footprint's row (TO-92, Footprint, footprints) and
the footprint in 3D, as the pane opens it (its 3D model is not installed on CI, so its copper and pads are drawn); the
row chosen, which enables Remove and Edit; and the 2D view after the 2D toggle. Before any picture it checks a footprint
is drawn and that the toggle changes the preview both ways, so a machine that made no 3D view fails plainly.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor
from case_symbol_models_panel import POINTER_REST, bottom_under_canvas

# The footprint the case gives 74LS125, from the project's footprint library that every copy of the demo carries
FOOTPRINT = 'footprints:TO-92'

# Within the pane, from its top edge: its caption and the list's column header, then the first row
CAPTION_AND_HEADER = 46
ROW_HEIGHT = 20

# The 2D toggle sits at the top right of the preview, at the pane's right end, under the caption
TOGGLE_FROM_RIGHT = 22
TOGGLE_FROM_TOP = 34


# A drawn footprint has its pads in a strong color in both views; the 3D view draws the board under it in a dark green,
# and the 2D view its courtyard in lavender; the status text that stands in for a view ("The footprint was not found",
# "There is no preview available") is a warm grey on the panel, red the strongest of its channels. A pixel counts when
# it is strongly colored or green or blue leads the other two channels. The counted pixels must also span a good share
# of the preview's width or height, so a footprint drawn as a postage stamp in a strip of the area fails too.
SATURATION = 80
CHANNEL_LEAD = 12
# How much of the preview's width or height the counted pixels must span, by view: the 2D view fits the footprint's
# texts too, which leaves its pads and courtyard about two fifths of the height; a view squeezed into a strip of the
# area spans well under either
MINIMUM_SPAN = { '3D': 0.5, '2D': 0.35 }


def preview_region( session, top ):
    """The preview at the pane's right end: the right two fifths of the canvas's width, under the pane's caption."""
    canvas_x, _, canvas_width, _ = session.canvas_rectangle()
    return ( canvas_x + canvas_width * 3 // 5, top + 40, canvas_width * 2 // 5 - 8, 130 )


def drawn_span( session, region ):
    """How much of the region's width and height the counted pixels span, as fractions."""
    width, height = region[2], region[3]
    data = session._region_pixels( region )
    columns, rows = [], []

    for index in range( 0, len( data ), 3 ):
        red, green, blue = data[index], data[index + 1], data[index + 2]

        if max( red, green, blue ) - min( red, green, blue ) > SATURATION \
                or green - max( red, blue ) > CHANNEL_LEAD or blue - max( red, green ) > CHANNEL_LEAD:
            pixel = index // 3
            columns.append( pixel % width )
            rows.append( pixel // width )

    if not columns:
        return 0.0, 0.0

    return ( max( columns ) - min( columns ) + 1 ) / width, ( max( rows ) - min( rows ) + 1 ) / height


def check_footprint_drawn( session, top, view ):
    """Wait for the view to draw the footprint, filling a good share of the preview area."""
    region = preview_region( session, top )
    deadline = time.monotonic() + 60 * harness.TIME_SCALE
    span = ( 0.0, 0.0 )

    while time.monotonic() < deadline:
        span = drawn_span( session, region )

        if max( span ) >= MINIMUM_SPAN[view]:
            break

        time.sleep( 0.5 )

    session.check( max( span ) >= MINIMUM_SPAN[view],
                   'the %s preview drew no footprint across its area (it spans %.0f%% of the width and %.0f%% of '
                   'the height): it shows a status text, or draws the footprint too small'
                   % ( view, span[0] * 100, span[1] * 100 ) )
    session.wait_idle()


def check_3d_view_made( session, top, toggle ):
    """
    The pane opens in 3D, and shows 2D only where no 3D view can be made. So the 2D toggle must change the preview, and
    again back: if it changes nothing, this machine made no 3D view and the pictures would be the 2D view's.
    """
    region = preview_region( session, top )

    for view in ( '2D', '3D' ):
        before = session.capture( 'preview_before_%s' % view, region )
        session.click( *toggle )
        deadline = time.monotonic() + 10 * harness.TIME_SCALE
        changed = False

        while time.monotonic() < deadline and not changed:
            time.sleep( 0.2 )
            changed = session.pictures_differ( before, session.capture( 'preview_toward_%s' % view, region ) )

        session.check( changed,
                       'the 2D toggle changed nothing on the way to %s: this machine made no 3D view (the pane falls '
                       'back to 2D), or the toggle is not at %s' % ( view, str( toggle ) ) )
        session.move( *POINTER_REST )
        session.wait_idle()


def give_symbol_a_footprint( session ):
    """Make the session's copy of the demo give 74LS125 the footprint, before the editor reads the library."""
    copy_demo = session.copy_demo

    def copy_with_footprint():
        directory = copy_demo()
        path = os.path.join( directory, 'pic_programmer.kicad_sym' )

        with open( path, encoding = 'utf-8' ) as library:
            text = library.read()

        start = text.index( '(symbol "74LS125"' )
        field = re.compile( r'\(property "Footprint" ""' )
        found = field.search( text, start )
        session.check( found is not None, 'the demo library has no empty Footprint field for 74LS125' )
        text = text[:found.start()] + '(property "Footprint" "%s"' % FOOTPRINT + text[found.end():]

        with open( path, 'w', encoding = 'utf-8' ) as library:
            library.write( text )

        return directory

    session.copy_demo = copy_with_footprint


def case( session, arguments ):
    give_symbol_a_footprint( session )
    open_symbol_editor( session )

    session.move( *POINTER_REST )
    session.wait_idle()

    bottom = bottom_under_canvas( session )
    left, top = bottom[0], bottom[1]
    canvas_x, _, canvas_width, _ = session.canvas_rectangle()
    toggle = ( canvas_x + canvas_width - TOGGLE_FROM_RIGHT, top + TOGGLE_FROM_TOP )

    # A 3D view, before any picture is taken as the 3D one
    check_footprint_drawn( session, top, '3D' )
    check_3d_view_made( session, top, toggle )

    # The footprint's row, and the footprint in 3D
    session.check_picture( 'editor_pane_footprint', bottom )

    # Choosing the row enables Remove and Edit
    shown = session.capture( 'editor_pane_footprint_shown', bottom )
    session.click( left + 60, top + CAPTION_AND_HEADER + ROW_HEIGHT // 2 )
    session.wait_for_change( bottom, shown )
    session.move( *POINTER_REST )
    session.wait_idle()
    session.check_picture( 'editor_pane_row_chosen', bottom )

    # The 2D toggle shows the footprint in 2D
    chosen = session.capture( 'editor_pane_row_chosen_again', bottom )
    session.click( *toggle )
    session.wait_for_change( bottom, chosen )
    session.move( *POINTER_REST )
    session.wait_idle()
    check_footprint_drawn( session, top, '2D' )
    session.check_picture( 'editor_pane_2d', bottom )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_models_footprint' ) )

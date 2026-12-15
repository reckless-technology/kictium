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
The symbol editor's Editor pane (#303, piece 4). Ctrl+Shift+E on op-amp U2A in the schematic editor opens its library
symbol (74LS125) in the symbol editor, with the Editor pane under the canvas: the model list (Model, Type, Location,
Description), empty as the demo's 74LS125 carries no footprint and no simulation model, Add Footprint with its arrow,
Remove and Edit (both disabled with no model chosen), and the preview's "No footprint". Captured: the bottom of the
window with the pane. V P E hides the pane and shows it again.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor

# The left column's width in the 1600 x 1000 window: the Editor pane is right of it, under the canvas
LEFT_COLUMN_WIDTH = 262

# Where the pointer waits, off the canvas so its crosshair is not in the picture
POINTER_REST = ( 1590, 40 )


def bottom_under_canvas( session ):
    """The window under the canvas right of the left column: the Editor pane and the message panel under it."""
    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    window_width, window_height = session.window_size( session.window_id )
    top = canvas_y + canvas_height

    return ( LEFT_COLUMN_WIDTH, top, window_width - LEFT_COLUMN_WIDTH, window_height - top )


def case( session, arguments ):
    open_symbol_editor( session )

    session.move( *POINTER_REST )
    session.wait_idle()

    # Read with the pane shown, and kept for the pictures with it hidden, where the canvas reaches further down
    bottom = bottom_under_canvas( session )
    session.check_picture( 'editor_pane', bottom )

    # View > Panels > Editor hides the pane, and again shows it as it was
    shown = session.capture( 'editor_pane_shown', bottom )
    session.key( 'v', 'p', 'e' )
    session.wait_for_change( bottom, shown )
    session.wait_idle()
    session.check_picture( 'editor_pane_hidden', bottom )

    hidden = session.capture( 'editor_pane_hidden_again', bottom )
    session.key( 'v', 'p', 'e' )
    session.wait_for_change( bottom, hidden )
    session.wait_idle()
    session.check_picture( 'editor_pane', bottom )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_models_panel' ) )

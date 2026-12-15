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

# The bottom of the 1600 x 1000 window right of the left column: the Editor pane under the canvas, and the message
# panel under it
BOTTOM = ( 262, 680, 1338, 320 )

# Where the pointer waits, off the canvas so its crosshair is not in the picture
POINTER_REST = ( 1590, 40 )


def case( session, arguments ):
    open_symbol_editor( session )

    session.move( *POINTER_REST )
    session.wait_idle()
    session.check_picture( 'editor_pane', BOTTOM )

    # View > Panels > Editor hides the pane, and again shows it as it was
    shown = session.capture( 'editor_pane_shown', BOTTOM )
    session.key( 'v', 'p', 'e' )
    session.wait_for_change( BOTTOM, shown )
    session.wait_idle()
    session.check_picture( 'editor_pane_hidden', BOTTOM )

    hidden = session.capture( 'editor_pane_hidden_again', BOTTOM )
    session.key( 'v', 'p', 'e' )
    session.wait_for_change( BOTTOM, hidden )
    session.wait_idle()
    session.check_picture( 'editor_pane', BOTTOM )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_models_panel' ) )

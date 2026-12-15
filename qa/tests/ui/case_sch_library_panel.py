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
around the symbol, where the origin is two thin lines across the whole canvas. V P S hides the panel and shows it again.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor

# The library tree and the SCH Library panel share the left column of the 1600 x 1000 window, under the toolbar
LEFT_COLUMN = ( 0, 72, 262, 928 )

# The middle of the canvas, where the zoomed-to-fit symbol is drawn across its origin
CANVAS_MIDDLE = ( 400, 200, 800, 600 )


def case( session, arguments ):
    open_symbol_editor( session )

    # The panel fills in from the library on its own timer, twice a second (check_picture also waits for a match)
    time.sleep( 1.5 * harness.TIME_SCALE )
    session.wait_idle()
    session.check_picture( 'left_column', LEFT_COLUMN )

    # The editor zooms the symbol to fit as it opens it; the pointer goes where its crosshair is not in the picture
    session.move( 1500, 950 )
    session.wait_idle()
    session.check_picture( 'origin', CANVAS_MIDDLE )

    # View > Panels > SCH Library hides the panel, and again shows it as it was
    shown = session.capture( 'left_column_shown', LEFT_COLUMN )
    session.key( 'v', 'p', 's' )
    session.wait_for_change( LEFT_COLUMN, shown )
    session.check_picture( 'left_column_hidden', LEFT_COLUMN )

    hidden = session.capture( 'left_column_hidden_again', LEFT_COLUMN )
    session.key( 'v', 'p', 's' )
    session.wait_for_change( LEFT_COLUMN, hidden )
    session.check_picture( 'left_column', LEFT_COLUMN )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_library_panel' ) )

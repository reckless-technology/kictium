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
Remove and Edit (both disabled with no model chosen), and the preview's "There is no preview available". Captured:
the pane, without the message panel under it. V K E hides the pane and shows it again, and the canvas must then be as
it was.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import POINTER_REST, bottom_under_canvas, open_symbol_editor


def case( session, arguments ):
    open_symbol_editor( session )

    session.move( *POINTER_REST )
    session.wait_idle()

    # Read with the pane shown, and kept for the pictures with it hidden, where the canvas reaches further down
    bottom = bottom_under_canvas( session )
    canvas = session.canvas_rectangle()
    session.check_picture( 'editor_pane', bottom )
    canvas_before = session.capture( 'canvas_before_toggles', canvas )

    # View > Panels > Editor hides the pane, and again shows it as it was
    shown = session.capture( 'editor_pane_shown', bottom )
    session.key( 'v', 'k', 'e' )
    session.wait_for_change( bottom, shown )
    session.wait_idle()
    session.check_picture( 'editor_pane_hidden', bottom )

    hidden = session.capture( 'editor_pane_hidden_again', bottom )
    session.key( 'v', 'k', 'e' )
    session.wait_for_change( bottom, hidden )
    session.wait_idle()
    session.check_picture( 'editor_pane', bottom )

    # Hiding the pane and showing it again leaves the canvas as it was: the same zoom on the same symbol
    canvas_after = session.capture( 'canvas_after_toggles', canvas )
    session.check( not session.pictures_differ( canvas_before, canvas_after ),
                   'the canvas changed after the Editor pane was hidden and shown again (V K E twice)' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_models_panel' ) )

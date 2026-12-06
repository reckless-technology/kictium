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
Selection memories in pcbnew: a click inside footprint U3 selects it, Ctrl+1 stores the selection in memory 1 and Escape
clears it (the Properties panel is captured). Alt+1 recalls it: the Properties panel and the board show the same
selection as before. Ctrl+Q opens the Selection Memory panel, which is captured with memory 1 holding one object and
the other seven empty. Mask on and Recall on memory 1 dim everything that is not in the memory (the canvas is captured),
and Escape closes the panel.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

PANEL_TITLE = r'^Selection Memory'

# Inside the panel, from its top left corner: the Mask check box and the Recall button of memory 1
MASK_CHECKBOX = ( 40, 372 )
RECALL_ONE = ( 342, 27 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # inside the body of U3, clear of its pads and its text
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'selected', session.region( 'properties' ) )
    session.check_picture( 'canvas_selected', session.region( 'pcbnew_board_pours' ) )

    # Ctrl+1 stores the selection in memory 1, Escape clears the selection
    session.key( 'ctrl+1' )
    session.key( 'Escape' )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'cleared', session.region( 'properties' ) )

    # Alt+1 recalls it: the same selection as before
    session.key( 'alt+1' )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'recalled', session.region( 'properties' ) )
    session.check_picture( 'canvas_recalled', session.region( 'pcbnew_board_pours' ) )

    # Ctrl+Q opens the Selection Memory panel: memory 1 holds what was stored, the others are empty
    session.key( 'ctrl+q' )
    panel = harness.wait_for( lambda: session.search_windows( PANEL_TITLE ), 15, 'the Selection Memory panel' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == panel[0] ][0]
    session.check_picture( 'panel', geometry[2:6] )

    # Mask on, then Recall on memory 1: everything that is not in the memory is dimmed once the panel is closed
    panel_x, panel_y = geometry[2], geometry[3]
    session.click( panel_x + MASK_CHECKBOX[0], panel_y + MASK_CHECKBOX[1] )
    session.click( panel_x + RECALL_ONE[0], panel_y + RECALL_ONE[1] )
    session.wait_idle( None )

    # Escape closes the panel; the mask stays, and the editor still has its selection
    session.key( 'Escape', window = panel[0] )
    harness.wait_for( lambda: not session.search_windows( PANEL_TITLE ), 10, 'the panel to close' )
    session.wait_idle( session.region( 'pcbnew_board_pours' ) )
    session.check_picture( 'canvas_masked', session.region( 'pcbnew_board_pours' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'selection_memory_pcbnew' ) )

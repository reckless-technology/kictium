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
The fill fields of a paused polygon pour (P G, Tab, #298), as Altium's (21.7.2, the answer recorded on #298 on
2026-12-16). Captured: the Properties panel paused with Solid's fields (Remove Islands Less Than and its area, Arc
Approximation, Remove Necks Less Than and its width) and the rows for every style (Pour Over, Remove Dead Copper,
Optimal Void Rotation); then, Hatched chosen in Fill Style, the panel with Hatched's fields (Track Width, Grid Size,
Surround Pad With, Hatch Mode, Min Prim Length) instead of Solid's.

The Fill Style row's place in the panel is an estimate, below Layer and Name.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_polygon_pour_tab_pause import LAYER_ARROW, LAYER_VALUE, LIST_ITEM_STEP, POINTER

# The Fill Style row, two rows below Layer (Layer, Name, Fill Style), relative to the panel's top left
ROW_HEIGHT = 25
FILL_STYLE_VALUE = ( LAYER_VALUE[0], LAYER_VALUE[1] + 2 * ROW_HEIGHT )
FILL_STYLE_ARROW = ( LAYER_ARROW[0], LAYER_ARROW[1] + 2 * ROW_HEIGHT )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    panel = session.region( 'properties_panel_full' )

    session.move( *POINTER )
    session.key( 'p', 'g' )
    session.wait_input_handled()
    session.move( *POINTER )
    session.key( 'Tab' )
    session.wait_idle( panel )
    session.check_picture( 'paused_fill_solid', panel )

    # Hatched, the second item of the Fill Style list: its fields take Solid's place
    solid = session.capture( 'paused_fill_solid_again', panel )
    session.click( panel[0] + FILL_STYLE_VALUE[0], panel[1] + FILL_STYLE_VALUE[1] )
    session.wait_idle( panel )
    session.click( panel[0] + FILL_STYLE_ARROW[0], panel[1] + FILL_STYLE_ARROW[1] )
    session.wait_idle( panel )
    session.click( panel[0] + FILL_STYLE_VALUE[0], panel[1] + FILL_STYLE_VALUE[1] + LIST_ITEM_STEP )
    session.wait_for_change( panel, solid )
    session.move( *POINTER )
    session.wait_idle( panel )
    session.check_picture( 'paused_fill_hatched', panel )

    # Esc resumes, and a second ends placement with no pour started
    session.key( 'Escape' )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_fill_fields' ) )

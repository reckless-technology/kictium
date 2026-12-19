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
2026-12-16), with Fill Style as Altium's three buttons (#760). Captured: the Properties panel paused with Solid's
fields (Remove Islands Less Than and its area, Arc Approximation, Remove Necks Less Than and its width), the rows for
every style (Pour Over across the whole row, Remove Dead Copper, Optimal Void Rotation) and the Outline Vertices table,
empty before the first corner; then, None's button clicked, the panel with None's fields (Track Width, Surround Pad
With, Min Prim Length) in their place; then, Left pressed on the buttons, Hatched chosen and its fields (Track Width,
Grid Size, Surround Pad With, Hatch Mode's four buttons, Min Prim Length). The pane's default width is too narrow for
Hatch Mode's names, so its buttons read 90°, 45°, Horiz. and Vert.; the full names are in their tooltips.

Every picture is taken with the pointer on the canvas, away from the panel, so no tooltip of the panel's can be in it.

The Fill Style row's place in the panel is an estimate, below Layer and Name.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_polygon_pour_tab_pause import LAYER_ARROW, LAYER_VALUE, POINTER

# The Fill Style row, two rows below Layer (Layer, Name, Fill Style), relative to the panel's top left. Its buttons
# span the row, so a point at the row's right end, where Layer's arrow is, is on the last button, None.
ROW_HEIGHT = 25
FILL_STYLE_NONE = ( LAYER_ARROW[0], LAYER_VALUE[1] + 2 * ROW_HEIGHT )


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

    # None's button: its fields take Solid's place at once
    solid = session.capture( 'paused_fill_solid_again', panel )
    session.click( panel[0] + FILL_STYLE_NONE[0], panel[1] + FILL_STYLE_NONE[1] )
    session.wait_for_change( panel, solid )
    session.move( *POINTER )
    session.wait_idle( panel )
    session.check_picture( 'paused_fill_none', panel )

    # The buttons keep the focus the click gave them, with the pointer back over the canvas (which takes the focus only
    # from what is not an input): Left chooses the button before, Hatched. The key goes to the focused control, not to
    # the frame, which a refocus would make it
    none = session.capture( 'paused_fill_none_again', panel )
    session.key( 'Left', refocus = False )
    session.wait_for_change( panel, none )
    session.wait_idle( panel )
    session.check_picture( 'paused_fill_hatched', panel )

    # Esc resumes, and a second ends placement with no pour started
    session.key( 'Escape' )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_fill_fields' ) )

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
#
"""
A board's vias draw the same when it has just been loaded as when they are drawn again (#561, #560). The editor draws
the board once while it is still putting it in place, before the board's connectivity is built and its rules are
compiled, and a via that keeps copper only on its connected layers reads connectivity to know where. Once the load is
done every via must be drawn again: on the Jetson AGX Thor baseboard demo some kept the load's drawing, without the
rings their connections give them, until something drew them again, such as the first OK in the rules editor.

Sketch Vias, turned on and off, draws every via again from the board as it is. Both pictures are taken in this run, so
the case keeps no reference picture of the board. View > Redraw is no check of this: it paints the drawing the editor
already holds.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DEMO = 'jetson-agx-thor-baseboard'

# The heads-up display at the canvas's top left, in the picture's own coordinates: it shows where the pointer last was
# over the canvas
HEADS_UP_DISPLAY = ( 0, 0, 340, 100 )

# Off the canvas, so that no picture shows a cursor or a hover
PARKED = ( 5, 995 )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = DEMO + '.kicad_pcb' )

    canvas = session.canvas_rectangle()
    session.move( *PARKED )
    loaded = session.capture( 'loaded', canvas )

    toggle = session.position( 'pcb', 'via_sketch' )
    session.click( *toggle )
    session.move( *PARKED )
    sketched = session.capture( 'sketched', canvas )

    # The toggle was hit: the vias are outlines now
    session.check( session.compare_files( sketched, loaded, masks = ( HEADS_UP_DISPLAY, ) ) > 0,
                   'Sketch Vias changed nothing in the drawing' )

    session.click( *toggle )
    session.move( *PARKED )
    redrawn = session.capture( 'redrawn', canvas )

    differing = session.compare_files( redrawn, loaded, masks = ( HEADS_UP_DISPLAY, ) )
    session.check( differing == 0, 'the vias drawn again differ from the loaded drawing in %d pixels' % differing )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'load_drawing', demo = DEMO ) )

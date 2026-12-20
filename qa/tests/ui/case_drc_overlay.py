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
The DRC violation overlay (design 5.3): after a run against a 100 mil clearance rule around one resistor, the violating objects are
filled in the DRC color and covered with a pattern in the canvas color (circles with crosses where an object is large
enough, dots and an outline where it is not), the required value is written at the gaps once the zoom is close enough
to read it, and KiCad's marker glyph is not drawn. The board is captured zoomed to fit, nearer and close up.

The check is run from the Design Rule Checker (T D, Run Design Rule Check...), which opens the Messages panel; the panel is
closed again (V P M) so that the canvas is the size the pictures were taken at.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import drc_dialog as checker

ZOOM_IN_BUTTON = ( 417, 45 )

# the canvas below the heads-up display, whose cursor coordinates would change with the pointer
BOARD_REGION = ( 36, 215, 982, 690 )


def zoom_in( session, times ):
    for _ in range( times ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    # The rule is read when the check runs, so it can be written after the editor has started
    checker.write_rules( session )

    checker.run_check( session )

    # The panel opened by the run is closed again, and the canvas is as it was
    session.key( 'v', 'p', 'm' )
    session.wait_idle( None )

    # Keep the pointer off the canvas: it would draw the cursor and change the heads-up display
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'fit', BOARD_REGION )

    zoom_in( session, 3 )
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'near', BOARD_REGION )

    zoom_in( session, 2 )
    session.move( 700, 990 )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'close', BOARD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drc_overlay' ) )

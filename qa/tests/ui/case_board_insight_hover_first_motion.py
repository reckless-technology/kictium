#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
"""
Board Insight's hover box needs a real motion over the canvas (#432). The pointer rests over the canvas before the
editor starts, and the hover is on with a short delay: after several delays with no motion the canvas is unchanged (no
box at the canvas corner or anywhere else). A motion at the same position, as the system sends when a window appears
under a resting pointer, does not open it either. Two moves of the pointer (the first only teaches the position) and a
rest for the delay then draw the box, so the region differs from the picture before it.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DELAY_SECONDS = 0.5


def case( session, arguments ):
    canvas_center = session.position( 'pcbnew', 'canvas_center' )
    region = ( canvas_center[0] - 250, canvas_center[1] - 150, 500, 300 )
    corner = ( 0, 0, 1280, 800 )

    # The pointer is over the canvas when the window opens, and no motion event follows
    session.move( *canvas_center )
    session.launch( 'pcbnew', extra_editor = { 'aui': { 'hover_on': True, 'hover_delay_ms': 500 } } )
    session.wait_idle( None )

    before = session.capture( 'no_motion_before', corner )
    time.sleep( DELAY_SECONDS * 4 )
    session.wait_idle( None )
    after = session.capture( 'no_motion_after', corner )

    session.check( not session.pictures_differ( before, after ), 'a hover box opened before any pointer motion' )

    # A synthetic motion at the same position, as the system sends when a window appears under a resting pointer,
    # does not open it either
    session.move( *canvas_center )
    time.sleep( DELAY_SECONDS * 4 )
    session.wait_idle( None )
    synthetic = session.capture( 'synthetic_motion', corner )

    session.check( not session.pictures_differ( after, synthetic ), 'a hover box opened after a same-position motion' )

    # The first real motion teaches the position, the next one and a rest for the delay open the box
    session.move( canvas_center[0] + 20, canvas_center[1] + 15 )
    session.move( canvas_center[0] + 40, canvas_center[1] + 30 )
    time.sleep( DELAY_SECONDS * 4 )
    session.wait_idle( None )
    moved = session.capture( 'motion_then_rest', corner )

    session.check( session.pictures_differ( after, moved ), 'no hover box opened after a motion and the delay' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_insight_hover_first_motion' ) )

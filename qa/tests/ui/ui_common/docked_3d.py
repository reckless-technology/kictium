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
Steps of the docked 3D viewer cases: park the pointer off both canvases, and switch the view with a key.
"""

import time

import kicad_ui_harness as harness

# The heads-up display at the 2D canvas's top left, in the canvas picture's own coordinates. It shows where the pointer
# last was over the canvas, which the canvas reads again when it is shown, so it is no part of the view being kept.
HEADS_UP_MASK = ( 0, 0, 420, 110 )


def park_pointer( session, canvas ):
    """Put the pointer on the empty end of the tab strip, off both canvases, so neither draws a hover or a cursor."""
    x, y, width, height = canvas
    session.move( x + width - 40, y - session.canvas_shift( 'pcb' ) // 2 )


def switch( session, key, region, baseline, description ):
    """Press a mode key and wait for the board's region to change from the baseline and settle."""
    started = time.monotonic()
    session.key( key )

    try:
        session.wait_for_change( region, baseline, timeout = 60 )
    except harness.CaseFailure:
        raise harness.CaseFailure( '%s: the board did not change after %s' % ( description, key ) )

    elapsed = time.monotonic() - started
    session.wait_idle( region )
    return elapsed

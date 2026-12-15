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
The zoom readout after a resize (#303, found by the Editor pane's case on a CI machine whose editors open small). While
the view is still the one Fit Document left, a resize fits it again; the status bar's zoom (and the zoom box) must show
the new zoom, not the one from before the resize. The case fits the schematic editor (V D), makes its window smaller,
captures the status bar, then fits again: a fit that changes nothing must leave the status bar as it was.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The smaller window the case resizes the editor to, and where the pointer waits, on the toolbar, off the canvas
SMALL = ( 1200, 760 )
POINTER_REST = ( 1150, 40 )

# The status bar's height at the window's bottom edge
STATUS_BAR_HEIGHT = 30


def status_bar( session ):
    width, height = session.window_size( session.window_id )
    return ( 0, height - STATUS_BAR_HEIGHT, width, STATUS_BAR_HEIGHT )


def case( session, arguments ):
    session.start_editor( 'sch' )
    session.move( *POINTER_REST )

    # Fit Document: the view is the automatic fit, which a resize fits again
    session.key( 'v', 'd' )
    session.wait_idle()

    session._run( [ 'xdotool', 'windowsize', '--sync', str( session.window_id ), str( SMALL[0] ), str( SMALL[1] ) ] )
    session.move( *POINTER_REST )
    session.wait_idle()
    resized = session.capture( 'status_bar_after_resize', status_bar( session ) )

    # Fit Document again changes nothing, so the readouts must already have been right
    session.key( 'v', 'd' )
    session.wait_idle()
    fitted = session.capture( 'status_bar_after_fit', status_bar( session ) )

    session.check( not session.pictures_differ( resized, fitted ),
                   'the status bar changed when Fit Document followed a resize: its zoom was stale after the resize' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'zoom_readout_after_resize' ) )

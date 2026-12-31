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
A click on Cancel in the older rule checker while the check runs (#1206). The click waits until the run is over, when the
button reads Close, and must not close the dialog. The checker is opened from the Plot dialog, and Run DRC and the place
of the Cancel button are clicked one after the other.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

PLOT_TITLE = r'^Plot$'
CHECKER_TITLE = r'^Design Rules Checker$'

# The Plot dialog's Run DRC... button, from the dialog's left and bottom edges
PLOT_RUN_DRC = ( 60, -25 )

# The checker's Run DRC and Cancel buttons, from the dialog's right and bottom edges
RUN_DRC = ( -62, -46 )
CANCEL = ( -156, -46 )


def open_dialog( session, title ):
    """Wait for a dialog to open and settle, and return its window."""
    window = harness.wait_for( lambda: session.search_windows( title ), 15, 'the window %s' % title )[0]
    session.wait_idle( None )
    return window


def is_mapped( session, title ):
    return title.strip( '^$' ) in [ window[1] for window in session.mapped_windows() ]


def case( session, arguments ):
    session.start_editor( 'pcb' )

    session.key( 'f', 'l' )
    left, top, _width, height = session.window_geometry( open_dialog( session, PLOT_TITLE ) )
    session.click( left + PLOT_RUN_DRC[0], top + height + PLOT_RUN_DRC[1] )

    checker = open_dialog( session, CHECKER_TITLE )
    left, top, width, height = session.window_geometry( checker )

    def button( offset ):
        return [ str( left + width + offset[0] ), str( top + height + offset[1] ) ]

    # One command, so that the second click is made while the run holds the editor
    session._run( [ 'xdotool', 'mousemove', *button( RUN_DRC ), 'click', '1', 'sleep', '0.05',
                    'mousemove', *button( CANCEL ), 'click', '1' ] )
    session.wait_idle( None, timeout = 120, interval = 1.0, equal_captures = 3 )
    session.check( is_mapped( session, CHECKER_TITLE ), 'a Cancel clicked during the check closed the checker' )

    # The focus is still in the dialog, so Escape closes it
    session.key( 'Escape', refocus = False )
    harness.wait_for( lambda: not is_mapped( session, CHECKER_TITLE ), 15, 'the checker to close on Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drc_late_cancel' ) )

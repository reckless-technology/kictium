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
The pour properties' Fill page (#298): on a board with one pour, GND Top, saved as None (outline only), the Polygon
Manager opens with it selected and its properties beside the list. This first pass pictures the whole manager, which
places the Fill page's tab and controls for the steps that follow it: the page with None and the pour-over row,
Hatched with Hatch mode, Surround pads with and Min prim length, 45 Degree setting the orientation, and a custom
orientation clearing the mode. Cancelling the manager leaves the board unwritten. The mode and orientation table is
the unit test PolygonPours/TheHatchModeReadsBackAsAltiumShowsIt.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
BOARD_FILE = 'pour_fill.kicad_pcb'


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = BOARD_FILE )

    board_path = os.path.join( session.project_directory, BOARD_FILE )

    with open( board_path, 'rb' ) as handle:
        board_before = handle.read()

    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    window = session.window_geometry( dialog )

    # The pointer rests above the dialog, so no tool tip or hover is in the picture
    session.move( window[ 0 ] + 300, max( 0, window[ 1 ] - 20 ) )
    session.wait_idle( window )
    session.check_picture( 'manager', window )

    # Cancel the manager: the board file has not been written
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close' )

    with open( board_path, 'rb' ) as handle:
        session.check( handle.read() == board_before, 'cancelling changed ' + BOARD_FILE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_fill_page', demo = 'pour_fill' ) )

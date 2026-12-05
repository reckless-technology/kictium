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
# <http://www.gnu.org/licenses/>.
"""
G opens the PCB grid list at the cursor with Altium's seven mil and seven millimeter steps, Grid Properties, Grid
Overrides and the Snap Grid X and Y submenus; Ctrl+G opens the Cartesian Grid Editor.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = harness.CanvasTop( 38, 108, 390, 100 )
MENU_REGION = ( 380, 280, 330, 600 )
MENU_POINT = ( 500, 300 )


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )
    session.move( *MENU_POINT )
    session.wait_idle( HUD_REGION )
    session.key( 'g' )
    session.wait_idle( MENU_REGION )
    session.check_picture( 'grid_list', MENU_REGION )
    session.key( 'Escape' )
    session.wait_idle( MENU_REGION )

    # Ctrl+G: the Cartesian Grid Editor
    session.key( 'ctrl+g' )
    dialog = harness.wait_for( lambda: session.search_windows( r'^Cartesian Grid Editor' ), 15, 'the Cartesian Grid Editor' )[ 0 ]
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: not session.search_windows( r'^Cartesian Grid Editor' ), 15, 'the editor to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'grid', demo = 'board_shape' ) )

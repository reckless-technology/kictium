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
Opening the footprint editor for the UI cases: the PCB editor starts on the demo project, and Tools > Footprint Editor
(T F) opens the editor in a window of its own, which the case then sizes to the screen like the PCB editor's. The demo's
project library "footprints" holds four footprints (40tex-Ell600, RV2X4, SolderJumper-2 and TO-92), which the library
tree and the PCB Library panel list.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Where things are in the footprint editor's window (1600 x 1000) with the PCB Library panel under the library tree
MENU_BAR = ( 0, 0, 480, 28 )
MENUS = { 'file': ( 19, 14 ), 'edit': ( 59, 14 ), 'view': ( 103, 14 ), 'project': ( 157, 14 ), 'place': ( 213, 14 ),
          'tools': ( 262, 14 ), 'reports': ( 320, 14 ), 'window': ( 388, 14 ), 'help': ( 446, 14 ) }

# The PCB Library panel's rows and buttons, from the top of the Footprints list
PANEL = ( 0, 340, 252, 600 )
PANEL_MASK_BOX = ( 150, 380 )
PANEL_APPLY = ( 40, 415 )
PANEL_CLEAR = ( 118, 415 )
FOOTPRINT_ROWS = { '40tex-Ell600': ( 60, 568 ), 'RV2X4': ( 60, 593 ), 'SolderJumper': ( 60, 618 ), 'TO-92': ( 60, 643 ) }
PANEL_BUTTONS = { 'place': ( 33, 694 ), 'add': ( 92, 694 ), 'delete': ( 152, 694 ), 'edit': ( 216, 694 ) }
FIRST_PRIMITIVE_ROW = ( 60, 771 )


def open_footprint_editor( session ):
    """Start the PCB editor, open the footprint editor from Tools, and make its window the case's."""
    session.start_editor( 'pcbnew' )
    session.key( 't', 'f' )

    window = session.wait_for_window( r'Footprint Editor', 90 )
    session._run( [ 'xdotool', 'windowsize', str( window ), '1600', '1000' ] )
    session._run( [ 'xdotool', 'windowmove', str( window ), '0', '0' ] )
    session.window_id = window
    session.raise_window( window )
    session.wait_idle()

    # The panel fills in from the library on its own timer: wait for the first footprint's row to be drawn
    harness.wait_for( lambda: session.pixel( 20, 568 ) != session.pixel( 20, 520 ), 30, 'the PCB Library panel' )
    session.wait_idle()
    return window

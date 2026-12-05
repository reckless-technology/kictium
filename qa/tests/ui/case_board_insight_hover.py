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
Board Insight's hover mode (#223). The hover is on (the harness turns it off for every other case, which would
otherwise get a box whenever its pointer rests), with a delay of four seconds so that the picture after the pointer
moves away is taken before it has rested again. Resting the pointer on a pad of the demo board for the delay draws the
translucent box beside it: cursor, delta, layer, grid, net and class, component, value and footprint. Moving the
pointer takes the box away. Ctrl + middle click over the pad opens the clarification menu with every object under the
cursor. The pictures are compared with stored references.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

ZOOM_IN_BUTTON = ( 417, 45 )

# A pad of the demo board at the zoom the case sets, and the region that holds the box beside the pointer
PAD = ( 265, 457 )
BOX_REGION = ( 250, 440, 600, 200 )
EMPTY = ( 760, 330 )


def case( session, arguments ):
    session.start_editor( 'pcbnew', extra_editor = { 'aui': { 'hover_on': True, 'hover_delay_ms': 4000,
                                                               'hover_opacity_percent': 75 } } )

    for _ in range( 3 ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( None )

    # The first motion over the canvas only teaches the hover its pointer position, so the pointer goes by the empty
    # place first; resting on the pad for the delay then draws the box beside the pointer
    session.move( *EMPTY )
    time.sleep( 0.5 )
    session.move( *PAD )
    time.sleep( 5.0 )
    session.wait_idle( None )
    session.check_picture( 'pad', BOX_REGION )

    # Moving the pointer takes it away (and the picture is taken before the pointer has rested again for the delay)
    session.move( *EMPTY )
    session.check_picture( 'moved_away', BOX_REGION )

    # Ctrl + middle click over the pad opens the clarification menu with every object under the cursor
    session.click( *PAD, button = 2, modifier = 'ctrl' )
    time.sleep( 1.0 )
    session.wait_idle( None )
    session.check_picture( 'insight_menu', BOX_REGION )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_insight_hover' ) )

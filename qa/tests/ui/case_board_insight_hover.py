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
Board Insight's hover mode (#223). The hover is on (the harness turns it off for every other case, which would
otherwise get a box whenever its pointer rests), with a delay of four seconds so that the picture after the pointer
moves away is taken before it has rested again. Resting the pointer on a pad of the demo board for the delay draws the
translucent box beside it: cursor, delta, layer, grid, net and class, component, value and footprint. Moving the
pointer takes the box away. Ctrl + middle click over the pad opens the clarification menu with every object under the
cursor. The pictures are compared with stored references.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

ZOOM_IN_BUTTON = ( 417, 45 )

# A pad of the demo board at the zoom the case sets, and the region that holds the box beside the pointer
PAD = ( 265, 457 )
BOX_REGION = ( 250, 440, 600, 200 )
EMPTY = ( 760, 330 )


def case( session, arguments ):
    session.start_editor( 'pcb', extra_editor = { 'aui': { 'hover_on': True, 'hover_delay_ms': 4000,
                                                               'hover_opacity_percent': 75 } } )

    for _ in range( 3 ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( None )

    # What the region shows with no box in it, to tell the box's arrival and its going from
    session.wait_idle( None )
    without_box = session.capture( 'without_box', BOX_REGION )

    # The first motion over the canvas only teaches the hover its pointer position, so the pointer goes by the empty
    # place first, and the editor reads that move before the next is sent (a starved editor would merge the two into
    # one); resting on the pad for the delay then draws the box beside the pointer, which is waited for in the
    # region itself
    session.move( *EMPTY )
    session.wait_input_handled()
    session.move( *PAD )
    session.wait_input_handled()
    session.wait_for_change( BOX_REGION, without_box, timeout = 60 )
    session.wait_idle( None )
    session.check_picture( 'pad', BOX_REGION )

    # Moving the pointer takes it away: wait for the region to look as it did without the box (and the picture is
    # taken before the pointer has rested again for the delay)
    session.move( *EMPTY )
    session.wait_input_handled()
    session.wait_for_picture( BOX_REGION, without_box, 'the hover box to go away' )
    session.check_picture( 'moved_away', BOX_REGION )

    # Ctrl + middle click over the pad opens the clarification menu with every object under the cursor
    known = [ window[0] for window in session.mapped_windows() ]
    session.click( *PAD, button = 2, modifier = 'ctrl' )
    session.wait_for_popup( known )
    session.wait_idle( None )
    session.check_picture( 'insight_menu', BOX_REGION )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_insight_hover' ) )

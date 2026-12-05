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
Measure Primitives (R P), issue 302: the prompts "Choose First Primitive" and "Choose Second Primitive" in the
heads-up display and the status bar, a click on nothing that leaves the prompt up, a Clearance box with the two pads
and the edge-to-edge distance, the yellow tag that stays on the board, the command asking for a first primitive again,
Esc ending it, and Shift+C taking the tag away. The distance is the design rule checker's shape distance, checked
against the pads' coordinates in the box.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = harness.CanvasTop( 38, 108, 700, 130 )
BOX_TITLE = r'^Clearance'

# the first pad of R10, a pad of C5 beside it, and a place with nothing to measure
FIRST_PAD = ( 296, 257 )
SECOND_PAD = ( 383, 265 )
NOTHING = ( 500, 840 )
EMPTY_CANVAS = ( 900, 850 )
# the tag between the two pads and what is around it; the cursor's crosshair is clear of it
TAG_REGION = ( 230, 225, 300, 90 )

# The bottom of the heads-up display, which reaches into the top left of the tag's region and changes with the prompt
HUD_ROWS = [ ( 0, 0, 200, 50 ) ]


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle()
    plain = session.capture( 'plain', TAG_REGION )

    session.key( 'r', 'p' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'first_hud', HUD_REGION )
    session.check_picture( 'first_status', session.region( 'pcbnew_tool_message' ) )

    # A click on nothing keeps asking for the first primitive
    session.click( *NOTHING )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'nothing_hud', HUD_REGION )

    session.click( *FIRST_PAD )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'second_hud', HUD_REGION )
    session.check_picture( 'second_status', session.region( 'pcbnew_tool_message' ) )

    session.click( *SECOND_PAD )
    box = session.wait_for_window( BOX_TITLE )
    session.wait_idle()
    session.check_picture( 'box', session.window_geometry( box ) )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: not session.search_windows( BOX_TITLE ), 10, 'the Clearance box to close' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle( HUD_REGION )

    # The command asks for a first primitive again, and the tag stays on the board
    session.check_picture( 'repeat_hud', HUD_REGION )
    tagged = session.capture( 'tagged', TAG_REGION )
    session.check( session.pictures_differ( plain, tagged, masks = HUD_ROWS ), 'the measurement left nothing on the board' )
    session.check_picture( 'tag', TAG_REGION )

    # Esc ends the command; the tag stays
    session.key( 'Escape' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'ended_hud', HUD_REGION )
    ended = session.capture( 'ended', TAG_REGION )
    session.check( not session.pictures_differ( tagged, ended, masks = HUD_ROWS ), 'ending the command changed the tag' )

    # Shift+C takes it away
    session.key( 'shift+c' )
    session.wait_idle( TAG_REGION )
    cleared = session.capture( 'cleared', TAG_REGION )
    session.check( not session.pictures_differ( plain, cleared, masks = HUD_ROWS ), 'Shift+C did not clear the tag' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'measure_primitives' ) )

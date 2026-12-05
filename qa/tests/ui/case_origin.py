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
Edit > Origin > Set (E O S) prompts "Select New Relative Origin" in the status bar and one click sets it, after which
the position readout is relative to that click; Reset (E O R) needs no prompt and puts the readout back.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = harness.CanvasTop( 38, 108, 390, 100 )
STATUS_REGION = ( 1200, 975, 400, 25 )   # the status bar's tool message

ORIGIN_POINT = ( 300, 400 )
READOUT_POINT = ( 400, 500 )


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )
    session.move( *READOUT_POINT )
    session.wait_idle( HUD_REGION )
    absolute = session.capture( 'absolute_hud', HUD_REGION )
    idle_status = session.capture( 'idle_status', STATUS_REGION )

    # Set: the prompt, then one click
    session.key( 'e', 'o', 's' )
    session.wait_for_change( STATUS_REGION, idle_status )
    session.check_picture( 'prompt', STATUS_REGION )
    prompt = session.capture( 'prompt_now', STATUS_REGION )
    session.click( *ORIGIN_POINT )
    session.wait_for_change( STATUS_REGION, prompt )

    # From now on the readout is relative to the click
    session.move( *READOUT_POINT )
    session.wait_idle( HUD_REGION )
    relative = session.capture( 'relative_hud', HUD_REGION )
    session.check( session.pictures_differ( absolute, relative ), 'the readout did not become relative' )
    session.check_picture( 'relative', HUD_REGION )

    # Reset needs no prompt
    session.key( 'e', 'o', 'r' )
    session.wait_idle( HUD_REGION )
    session.move( READOUT_POINT[0] + 1, READOUT_POINT[1] )
    session.move( *READOUT_POINT )
    session.wait_idle( HUD_REGION )
    session.check( not session.pictures_differ( absolute, session.capture( 'reset_hud', HUD_REGION ) ),
                   'Reset did not put the readout back' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'origin', demo = 'board_shape' ) )

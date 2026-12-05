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
Q, issue 302: one key toggles mm and mil in every place that says a distance: the heads-up display (its cursor line and
its grid and snap line), the status bar (the cursor, the delta and the grid), the grid box of the toolbar, and the tags
that a measurement left on the board. A second Q puts all of them back, checked against pictures taken before the first.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = harness.CanvasTop( 38, 108, 700, 130 )
STATUS_REGION = ( 0, 976, 1600, 24 )
GRID_REGION = ( 895, 68, 215, 34 )
TAG_REGION = ( 400, 320, 360, 260 )
BOX_TITLE = r'^Measure Distance'

START = ( 500, 400 )
END = ( 640, 480 )
EMPTY_CANVAS = ( 900, 850 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle()

    # A measurement leaves its tags, so that they are among what Q changes
    session.key( 'ctrl+m' )
    session.click( *START )
    session.carry( START, END )
    session.click( *END )
    box = session.wait_for_window( BOX_TITLE )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: not session.search_windows( BOX_TITLE ), 10, 'the result box to close' )
    session.click( *EMPTY_CANVAS, button = 3 )
    session.wait_idle()

    in_mm = { 'hud': session.capture( 'mm_hud', HUD_REGION ),
              'status': session.capture( 'mm_status', STATUS_REGION ),
              'grid': session.capture( 'mm_grid', GRID_REGION ),
              'tags': session.capture( 'mm_tags', TAG_REGION ) }

    session.key( 'q' )
    session.wait_idle()
    in_mil = { 'hud': session.capture( 'mil_hud', HUD_REGION ),
               'status': session.capture( 'mil_status', STATUS_REGION ),
               'grid': session.capture( 'mil_grid', GRID_REGION ),
               'tags': session.capture( 'mil_tags', TAG_REGION ) }

    for place in in_mm:
        session.check( session.pictures_differ( in_mm[place], in_mil[place] ), 'Q did not change the %s' % place )

    session.check_picture( 'mil_hud', HUD_REGION )
    session.check_picture( 'mil_status', STATUS_REGION )
    session.check_picture( 'mil_grid', GRID_REGION )
    session.check_picture( 'mil_tags', TAG_REGION )

    session.key( 'q' )
    session.wait_idle()

    for place, region in ( ( 'hud', HUD_REGION ), ( 'status', STATUS_REGION ), ( 'grid', GRID_REGION ),
                           ( 'tags', TAG_REGION ) ):
        again = session.capture( 'mm_again_' + place, region )
        session.check( not session.pictures_differ( in_mm[place], again ), 'a second Q did not put the %s back' % place )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'units_toggle' ) )

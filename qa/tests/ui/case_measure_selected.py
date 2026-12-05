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
Measure Selected Objects (R S), issue 302: with two footprints selected (R10 and C5, by a click and a Shift+click) it
shows the Clearance box between them and leaves the yellow tag on the board until Shift+C; with fewer selected it
says so in the info bar and measures nothing.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOX_TITLE = r'^Clearance'

# a pad of R10 and a pad of C5 beside it: a click on a pad selects its footprint
FIRST = ( 296, 257 )
SECOND = ( 383, 265 )
EMPTY_CANVAS = ( 900, 850 )
# the tag between the two parts and what is around it; the cursor's crosshair is clear of it
TAG_REGION = ( 230, 225, 300, 90 )
INFOBAR_REGION = harness.CanvasTop( 36, 100, 984, 60 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle()

    session.click( *FIRST )
    session.click( *SECOND, modifier = 'shift' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'selection', session.region( 'properties' ) )
    selected = session.capture( 'selected', TAG_REGION )

    session.key( 'r', 's' )
    box = session.wait_for_window( BOX_TITLE )
    session.wait_idle()
    session.check_picture( 'box', session.window_geometry( box ) )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: not session.search_windows( BOX_TITLE ), 10, 'the Clearance box to close' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle( TAG_REGION )

    tagged = session.capture( 'tagged', TAG_REGION )
    session.check( session.pictures_differ( selected, tagged ), 'the measurement left nothing on the board' )
    session.check_picture( 'tag', TAG_REGION )

    # Shift+C takes the tag away, and leaves the selection alone
    session.key( 'shift+c' )
    session.wait_idle( TAG_REGION )
    cleared = session.capture( 'cleared', TAG_REGION )
    session.check( not session.pictures_differ( selected, cleared ), 'Shift+C did not clear the tag' )

    # With one part selected there is nothing to measure between: the info bar says so
    session.key( 'Escape' )
    session.click( *FIRST )
    session.key( 'r', 's' )
    session.wait_idle( INFOBAR_REGION )
    session.check_picture( 'one_selected', INFOBAR_REGION )
    session.check( session.find_window( BOX_TITLE ) is None, 'a measurement was made from one selected part' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'measure_selected' ) )

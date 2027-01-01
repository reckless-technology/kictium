#!/usr/bin/env python3
#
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
A footprint with several extruded bodies on the 3D Models tab of Footprint Properties (#656): the "Body" selector, which
a footprint with one body does not show, chooses the body the controls edit, and OK keeps what was typed for each.
"""
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The footprint on the zoomed board, in window coordinates
FOOTPRINT = ( 527, 505 )
# Places in the dialog, from its top left corner.  It is centered, so where it lies in the window follows from its size,
# which the fonts decide
TAB_3D_MODELS = ( 428, 29 )
BODY_CHOICE = ( 177, 261 )
HEIGHT_FIELD = ( 231, 300 )
SOURCE_CHOICE = ( 258, 346 )
OK_BUTTON = ( 782, 880 )
# The "Extruded 3D Body" box: left, top, width, height
BODY_BOX = ( 10, 226, 822, 144 )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'body_select.kicad_pcb' )
    main_windows = { window[0] for window in session.mapped_windows() }
    session.double_click( *FOOTPRINT )

    def dialogs():
        return [ window for window in session.mapped_windows()
                 if window[0] not in main_windows and 'Footprint Properties' in window[1] ]

    dialog = harness.wait_for( dialogs, 30, 'Footprint Properties' )[0][0]
    session.wait_idle()
    behind = session.capture( 'behind' )
    session.raise_window( dialog )
    session.wait_for_change( None, behind )
    session.wait_idle()
    left, top, width = next( window[2:5] for window in dialogs() )
    box = ( left + BODY_BOX[0], top + BODY_BOX[1] ) + BODY_BOX[2:]

    def click_and_wait( place, region = box ):
        session.click( left + place[0], top + place[1] )
        session.wait_idle( region )

    def choose( place, step ):
        before = session.capture( 'before_choosing' )
        session.click( left + place[0], top + place[1] )
        session.wait_for_change( None, before )
        session.key( step, 'Return', refocus = False )
        session.wait_idle( box )

    click_and_wait( TAB_3D_MODELS, None )
    session.check_picture( 'first_body', box )

    choose( BODY_CHOICE, 'Down' )
    session.check_picture( 'second_body', box )
    click_and_wait( HEIGHT_FIELD )
    session.key( 'ctrl+a', '7', 'period', '5', window = dialog )
    session.wait_idle( box )

    # Back on the first body its own height shows, and undo has nothing of the second body's to put into it
    choose( BODY_CHOICE, 'Up' )
    session.check_picture( 'first_body_again', box )
    click_and_wait( HEIGHT_FIELD )
    session.key( 'ctrl+z', window = dialog )
    session.wait_idle( box )
    session.check_picture( 'first_body_after_undo', box )

    choose( BODY_CHOICE, 'Down' )
    session.check_picture( 'second_body_edited', box )

    # Naming a layer as the first body's source gives up its own outline, and leaves the second body's
    choose( BODY_CHOICE, 'Up' )
    choose( SOURCE_CHOICE, 'Down' )
    session.check_picture( 'first_body_from_a_layer', box )

    session.click( left + OK_BUTTON[0], top + OK_BUTTON[1] )
    harness.wait_for( lambda: not dialogs(), 30, 'Footprint Properties to close' )
    session.wait_idle()

    path = os.path.join( session.project_directory, 'body_select.kicad_pcb' )
    replaced = ( os.stat( path ).st_ino, os.stat( path ).st_mtime_ns )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: ( os.stat( path ).st_ino, os.stat( path ).st_mtime_ns ) != replaced, 30,
                      'the board to be saved' )

    with open( path, 'r' ) as handle:
        saved = handle.read()

    heights = re.findall( r'\(overall_height ([0-9.]+)\)', saved )

    if heights != [ '2', '7.5' ]:
        raise harness.CaseFailure( 'the bodies were saved with the heights %s, not 2 and 7.5' % heights )

    # The second body's outline starts at ( 1, -1 ); the first body's is gone with the choice of a layer
    outlines = re.findall( r'\(outline\s*\(pts\s*\(xy (\S+ \S+?)\)', saved )

    if outlines != [ '1 -1' ]:
        raise harness.CaseFailure( 'expected the second body to keep its outline alone, found outlines at %s'
                                   % outlines )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, '3d_body_select', demo = 'body_select' ) )

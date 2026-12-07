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
Undo after a Properties edit (#506): a track's Width edited in the Properties panel and committed with Enter is undone
by one Ctrl+Z from the canvas, whatever the focus was left on, and Ctrl+Y does the edit again. The board is read from
the file the editor saves, so the case does not depend on a picture.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions on the zoomed-to-fit test board in the 1600x1000 window
UPPER_TRACK = ( 400, 386 )       # the 0.25 mm track
WIDTH_VALUE = ( 1520, 228 )      # the Width row's value in the Properties panel
EMPTY_CANVAS = ( 800, 500 )      # clear of both tracks, to give the canvas the focus back
TRACKS_REGION = ( 100, 330, 840, 340 )   # both tracks and the board around them

WIDTH_PATTERN = re.compile( r'\(segment\s.*?\(width\s+([\d.]+)\)', re.DOTALL )


def saved_widths( session ):
    """Save the board and read the widths of its tracks, in file order."""
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )

    with open( session.project_path, 'r' ) as handle:
        return [ float( width ) for width in WIDTH_PATTERN.findall( handle.read() ) ]


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'multi_edit.kicad_pcb' )
    session.zoom_to_fit( 'pcbnew' )
    session.wait_idle()
    original = saved_widths( session )
    session.check( original == [ 0.25, 0.5 ], 'the test board does not start with a 0.25 mm and a 0.5 mm track' )

    session.click( *UPPER_TRACK )
    session.wait_idle( session.region( 'properties' ) )
    session.click( *WIDTH_VALUE )
    session.wait_idle()
    session.key( 'ctrl+a', '0', 'period', '4', 'Return' )
    session.wait_title( r'^\*', 10 )
    session.wait_idle()

    # Back to the canvas, which takes the focus out of the Width editor (it commits again as it loses the focus) and
    # takes the selection off; Ctrl+Z is pressed there
    session.click( *EMPTY_CANVAS )
    session.wait_idle()
    edited = saved_widths( session )
    session.check( edited == [ 0.4, 0.5 ], 'the edit saved %s' % edited )

    session.key( 'ctrl+z' )
    session.wait_idle()
    undone = saved_widths( session )
    session.check( undone == original, 'one Ctrl+Z left the widths at %s, not %s' % ( undone, original ) )

    session.key( 'ctrl+y' )
    session.wait_idle()
    redone = saved_widths( session )
    session.check( redone == edited, 'one Ctrl+Y left the widths at %s, not %s' % ( redone, edited ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'properties_width_undo', demo = 'multi_edit' ) )

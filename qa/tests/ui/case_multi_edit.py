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
#
"""
Multi-object Properties (#244): select two tracks of different widths, 0.25 mm and 0.5 mm, with a click and a Shift+click.
The Properties panel names the kind and the count and shows * for the Width they do not share. One edit of the Width
there, to 0.4 mm, applies to both: the picture shows two tracks alike, and the saved file has both widths at 0.4 mm and
nothing else changed.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions on the zoomed-to-fit test board in the 1600x1000 window
UPPER_TRACK = ( 400, 386 )       # the 0.25 mm track
LOWER_TRACK = ( 400, 622 )       # the 0.5 mm track
WIDTH_VALUE = ( 1520, 228 )      # the Width row's value in the Properties panel
EMPTY_CANVAS = ( 800, 500 )      # clear of both tracks, to give the canvas the focus back
TRACKS_REGION = ( 100, 330, 840, 340 )   # both tracks and the board around them

WIDTH_PATTERN = re.compile( r'\(segment\s.*?\(width\s+([\d.]+)\)', re.DOTALL )


def saved_widths( path ):
    """The widths of the tracks in a board file, in file order."""
    with open( path, 'r' ) as handle:
        return [ float( width ) for width in WIDTH_PATTERN.findall( handle.read() ) ]


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'multi_edit.kicad_pcb' )
    session.zoom_to_fit( 'pcbnew' )
    session.wait_idle()
    session.check( saved_widths( session.project_path ) == [ 0.25, 0.5 ],
                   'the test board does not start with a 0.25 mm and a 0.5 mm track' )
    session.check_picture( 'before', TRACKS_REGION )

    session.click( *UPPER_TRACK )
    session.click( *LOWER_TRACK, modifier = 'shift' )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'selected', session.region( 'properties' ) )

    # One edit of the shared Width, committed with Enter, applies to both tracks
    session.click( *WIDTH_VALUE )
    session.wait_idle()
    session.key( 'ctrl+a', '0', 'period', '4', 'Return' )
    session.wait_title( r'^\*', 10 )
    session.wait_idle()
    session.check_picture( 'edited', TRACKS_REGION )

    # Back to the canvas, so that Ctrl+S saves the board and not the text field
    session.click( *EMPTY_CANVAS )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )
    widths = saved_widths( session.project_path )
    session.check( widths == [ 0.4, 0.4 ], 'expected both saved tracks at 0.4 mm, saw %s' % widths )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'multi_edit', demo = 'multi_edit' ) )

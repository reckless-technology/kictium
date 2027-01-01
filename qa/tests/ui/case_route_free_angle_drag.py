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
A free-angle drag of a track's middle leaves its ends on what holds them (#1129), from a real press on
free_angle_drag's one track, which runs between two vias from (105, 155) to (155, 155) mm.  With track drag set to
free angle, the selected track is pressed nearer one via than the other and pulled square to it: the saved board has
two segments, which still start at the two vias and meet at a corner where the track was pulled.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# DRAG_FREE_ANGLE of TRACK_DRAG_ACTION
TRACK_DRAG_FREE_ANGLE = 2

# The screen position, on the zoomed-to-fit board in the 1600x1000 window (12.8 px a millimeter), of the point of the
# track at 112.3 mm, and how far it is pulled, past the 8 px drag threshold
TRACK_POINT = ( 300, 811 )
PULL = 30

BOARD_REGION = ( 150, 740, 760, 160 )
ENDS_MM = { ( 105.0, 155.0 ), ( 155.0, 155.0 ) }


def saved_segments( session ):
    """The ( start, end ) of every segment in the saved board, in millimeters."""
    with open( os.path.join( session.project_directory, 'free_angle_drag.kicad_pcb' ) ) as board_file:
        text = board_file.read()

    segments = []

    for match in re.finditer( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)', text ):
        x0, y0, x1, y1 = ( float( value ) for value in match.groups() )
        segments.append( ( ( x0, y0 ), ( x1, y1 ) ) )

    return segments


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'free_angle_drag.kicad_pcb',
                          extra_editor = { 'editing': { 'track_drag_action': TRACK_DRAG_FREE_ANGLE } } )
    session.click( *TRACK_POINT )
    session.wait_idle( BOARD_REGION )
    session.move( *TRACK_POINT )
    session.wait_editor_quiet()

    try:
        session._run( [ 'xdotool', 'mousedown', '1' ] )
        session.wait_input_handled()
        session.wait_editor_quiet()

        for offset in ( PULL // 2, PULL ):
            session.move( TRACK_POINT[0], TRACK_POINT[1] + offset )
            session.wait_input_handled()
            session.wait_editor_quiet()

        session.wait_idle( equal_captures = 2, interval = 0.3 )
    finally:
        session._run( [ 'xdotool', 'mouseup', '1' ] )
        session.wait_editor_quiet()

    session.wait_idle( BOARD_REGION )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*' )

    segments = saved_segments( session )
    points = [ point for segment in segments for point in segment ]
    corners = { point for point in points if point not in ENDS_MM }

    session.check( len( segments ) == 2 and ENDS_MM <= set( points ),
                   'the track does not run from via to via in two segments: %s' % ( segments, ) )
    session.check( len( corners ) == 1 and abs( min( corners )[0] - 112.3 ) < 1.0 and min( corners )[1] > 156.0,
                   'the segments do not meet where the track was pulled: %s' % ( segments, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_free_angle_drag', demo = 'free_angle_drag' ) )

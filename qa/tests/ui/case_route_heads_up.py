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
The heads-up display while routing, and the router keys that act on it (#218, piece 1). A short track is routed from a
pad on the demo board, and the display's routing lines are captured:

- `line`: the line of modes (corner, conflict, width and via-size sources, via, gloss) and the line of the net length
  with the track being laid, routed from a pad of a net that has copper already: its length is the net's plus the route's.
- `gauge`: Shift+G hides the net length and shows it again, and with no route running the key is still the heads-up
  display following the cursor.
- `gloss`: Ctrl+Shift+G steps the gloss through strong, off and weak, and round again.
- `accordion`: Shift+A finishes the route as laid and the length tuner takes over with the track just laid ready to
  tune; the board is saved to show that the route was kept.

Each case runs one scenario (--scenario), in an editor of its own.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The left pad of C2, and the points of the route below it (as in case_route_via_keys.py): a click at the first fixes the
# first segment, and the cursor rests at the second
START_PAD = ( 119, 504 )
FIRST_POINT = ( 150, 535 )
END_POINT = ( 245, 535 )

# The `line` scenario routes from a pad of a net that has copper already (Net-(Q2-B), 21.8428 mm of it before the route), so
# that the net length the display says is the net's and not the route's alone; the cursor rests 30 down and 25 along
NET_PAD = ( 443, 331 )
NET_POINT = ( 468, 361 )

# The heads-up display at the canvas's top left, tall enough for the routing lines and, for a route from a pad of a
# net with copper (D1-K, as here), the line that highlights the net above them
HUD_REGION = ( 38, 110, 520, 215 )

SEGMENT = re.compile( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)' )


def read_segments( session ):
    """The board file's segments, as ( start x, y, end x, y )."""
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        flat = re.sub( r'\s*\n\s*', ' ', handle.read() )

    flat = flat.replace( '(segment', '\n(segment' )
    return { match.groups() for match in SEGMENT.finditer( flat ) }


def start_tool( session ):
    """Route Single Track, waiting for the tool's prompt."""
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()


def start_route( session, is_tool_started = False ):
    """
    Route Single Track from the pad, with the first segment fixed and the cursor resting at the second point. The key
    starts the route where the pointer rests, so the pointer goes to the pad first: a route started with the pointer
    elsewhere starts there, in free space with no net, and the first click fixes the long track the router lays from
    there to the pad (188 mm, in this case's first references). The pad is on net D1-K, which has 37.204 mm of copper
    before the route, so the display's net length is that plus the fixed segment and the head.
    """
    if not is_tool_started:
        session.move( *START_PAD )
        session.wait_idle()
        start_tool( session )

    session.carry( START_PAD, FIRST_POINT )
    session.click( *FIRST_POINT )
    session.carry( FIRST_POINT, END_POINT )
    session.wait_idle( HUD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    if arguments.scenario == 'accordion':
        # The demo is in an older format and is converted when it is saved: save it first, so that what is read later
        # differs from this only by what the router made
        session.key( 'ctrl+s' )
        harness.wait_for( lambda: os.path.getsize( session.project_path ) > 0 and read_segments( session ), 30,
                          'the board to be saved' )
        session.wait_idle()
        baseline = read_segments( session )

    is_tool_started = False

    if arguments.scenario == 'gauge':
        # With the router on the stack and no route running, Shift+G is still the heads-up display following the
        # cursor (the display moves to the pointer), and again puts it back. The pointer is at the pad for the key,
        # which starts the route there (start_route)
        session.move( *START_PAD )
        session.wait_idle()
        start_tool( session )
        is_tool_started = True
        session.move( 400, 300 )
        session.wait_idle()
        corner = session.capture( 'corner', ( 38, 110, 700, 400 ) )
        session.key( 'shift+g' )
        session.wait_for_change( ( 38, 110, 700, 400 ), corner )
        session.wait_idle()
        session.key( 'shift+g' )
        session.wait_idle()
        session.check( not session.pictures_differ( corner, session.capture( 'corner_again', ( 38, 110, 700, 400 ) ) ),
                       'the display did not go back to its corner' )

    if arguments.scenario == 'line':
        # The key starts the route where the pointer rests, so the pointer goes to the pad first
        session.move( *NET_PAD )
        session.wait_idle()
        start_tool( session )
        session.carry( NET_PAD, NET_POINT )
        session.wait_idle( HUD_REGION )
    else:
        start_route( session, is_tool_started )

    if arguments.scenario == 'line':
        session.check_picture( 'routing_lines', HUD_REGION )
    elif arguments.scenario == 'gauge':
        session.check_picture( 'gauge_shown', HUD_REGION )
        session.key( 'shift+g' )
        session.wait_idle( HUD_REGION )
        session.check_picture( 'gauge_hidden', HUD_REGION )
        session.key( 'shift+g' )
        session.wait_idle( HUD_REGION )
        session.check_picture( 'gauge_shown_again', HUD_REGION )
    elif arguments.scenario == 'gloss':
        session.check_picture( 'gloss_start', HUD_REGION )

        for step in ( 'one', 'two', 'three' ):
            session.key( 'ctrl+shift+g' )
            session.wait_idle( HUD_REGION )
            session.check_picture( 'gloss_' + step, HUD_REGION )
    else:
        session.key( 'shift+a' )
        session.wait_idle()
        session.check_picture( 'tuner_picked', ( 40, 440, 300, 200 ), threshold = 40 )

        # The tuner is running with the track just laid under the cursor: a click starts the pattern on it and a second
        # click, further along, places it
        session.click( *END_POINT )
        session.carry( END_POINT, ( END_POINT[0], END_POINT[1] - 12 ) )
        session.wait_idle()
        session.check_picture( 'pattern_preview', ( 40, 440, 300, 200 ), threshold = 40 )
        session.click( END_POINT[0], END_POINT[1] - 12 )
        session.wait_idle()
        session.key( 'Escape' )
        session.key( 'Escape' )
        session.wait_idle()
        session.key( 'ctrl+s' )
        session.wait_idle()

        added = read_segments( session ) - baseline
        session.check( len( added ) >= 2, 'the route was not kept: %d new segments' % len( added ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_heads_up',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = [ 'line', 'gauge', 'gloss',
                                                                                'accordion' ] ) ) )

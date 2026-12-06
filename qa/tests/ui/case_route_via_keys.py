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
The router's via and layer keys (#219, #179), as Altium has them. A short track is routed from a pad on the demo board
and the board is saved, so the case reads what the router made from the file rather than from pixels:

- `2` places a via at the cursor and the route goes on on the layer it was on: one via, and every new segment on one layer.
- numpad `*` switches layer and carries a via on the cursor, which the next click places: one via, and new segments
  on two layers.
- Ctrl+Shift+wheel, with a route running, does what numpad `*` does.
- Ctrl+Shift+wheel with nothing running steps the active layer, which the layer toolbar shows.

Each case runs one of them (--scenario), in an editor of its own: a route that follows another in one session met the
state the first left behind, and the cases are there to show the keys, not that state.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The left pad of C2 (a through-hole pad, so any layer starts there), and the points in the free band below C2 that the
# route goes through: a click at the first fixes the first segment, so that the route has left its start pad (a layer
# change at the pad itself needs no via), the via is at the second and the route ends at the third
START_PAD = ( 119, 504 )
FIRST_POINT = ( 150, 535 )
VIA_POINT = ( 200, 535 )
END_POINT = ( 245, 535 )

# The part of the board the route is made in
ROUTE_REGION = ( 40, 440, 300, 200 )

# The active layer's name in the toolbar, and the layer tab bar under the canvas
LAYER_BOX = ( 700, 66, 160, 38 )
TAB_BAR = ( 36, 906, 984, 36 )

SEGMENT = re.compile( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)[^\n]*?\(layer "([^"]+)"\)' )
VIA = re.compile( r'\(via\b[^\n]*?\(at ([-\d.]+) ([-\d.]+)\)' )


def read_board( session ):
    """The board file's segments, as ( start x, y, end x, y, layer ), and its vias, as ( x, y )."""
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        text = handle.read()

    # a form may span lines: join them so that one form is one line to the patterns
    flat = re.sub( r'\s*\n\s*', ' ', text )
    flat = flat.replace( '(segment', '\n(segment' ).replace( '(via', '\n(via' ).replace( '(arc', '\n(arc' )
    flat = flat.replace( '(footprint', '\n(footprint' ).replace( '(zone', '\n(zone' )

    segments = { match.groups() for match in SEGMENT.finditer( flat ) }
    vias = { match.groups() for match in VIA.finditer( flat ) }
    return segments, vias


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    if arguments.scenario == 'wheel_idle':
        run_idle_wheel( session )
        return

    # The demo is in an older format and is converted when it is saved: save it first, so that what is read later
    # differs from this only by what the router made
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.path.getsize( session.project_path ) > 0 and read_board( session )[1], 30,
                      'the board to be saved' )
    session.wait_idle()
    baseline_segments, baseline_vias = read_board( session )
    session.check( len( baseline_vias ) > 0, 'the saved board has no vias to compare against' )

    # Route Single Track, a click on the pad, and a click that fixes the first segment, so that the route has left its
    # start pad and the layer keys need a via
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcbnew_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcbnew_tool_message' ), idle )
    session.wait_idle()
    session.click( *START_PAD )
    session.carry( START_PAD, FIRST_POINT )
    session.click( *FIRST_POINT )
    session.carry( FIRST_POINT, VIA_POINT )

    if arguments.scenario == 'two':
        session.key( '2' )
    elif arguments.scenario == 'star':
        session.key( 'KP_Multiply' )
    else:
        wheel( session, 5 )

    session.wait_idle()
    session.check_picture( 'via_on_cursor', ROUTE_REGION )
    session.click( *VIA_POINT )
    session.wait_idle()
    session.check_picture( 'via_placed', ROUTE_REGION, threshold = 40 )

    # The heads-up display names the layers the route is on and the router's mode, which starts as Shove
    session.check_picture( 'hud_placed', session.region( 'pcbnew_hud' ) )

    session.carry( VIA_POINT, END_POINT )
    session.double_click( *END_POINT )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()

    segments, vias = read_board( session )
    segments, vias = segments - baseline_segments, vias - baseline_vias
    layers = { segment[4] for segment in segments }
    session.check( len( vias ) == 1, 'the route has %d new vias, not one' % len( vias ) )
    session.check( len( segments ) >= 3, 'the route has %d new segments' % len( segments ) )

    if arguments.scenario == 'two':
        session.check( len( layers ) == 1, '2 did not stay on the layer: the new segments are on %r' % sorted( layers ) )
    else:
        session.check( len( layers ) == 2,
                       'the key did not change layer: the new segments are on %r' % sorted( layers ) )


def run_idle_wheel( session ):
    """Ctrl+Shift+wheel with nothing running steps the active layer through the visible layers, and back."""
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    before = session.capture( 'layer_before', LAYER_BOX )
    session.check_picture( 'layer_top', LAYER_BOX )
    wheel( session, 5 )
    session.wait_for_change( LAYER_BOX, before )
    session.wait_idle()
    session.check_picture( 'layer_next', LAYER_BOX )
    session.check_picture( 'tab_next', TAB_BAR )
    wheel( session, 4 )
    session.wait_idle()
    after = session.capture( 'layer_after', LAYER_BOX )
    session.check( not session.pictures_differ( before, after ), 'the wheel the other way did not step back' )


def wheel( session, button ):
    """One notch of Ctrl+Shift+wheel at the pointer: button 4 is wheel up (the top layer), 5 wheel down (the bottom)."""
    session.wait_editor_quiet()
    session._run( [ 'xdotool', 'keydown', 'ctrl', 'keydown', 'shift' ] )

    try:
        session._run( [ 'xdotool', 'click', str( button ) ] )
        session.wait_editor_quiet()
    finally:
        session._run( [ 'xdotool', 'keyup', 'shift', 'keyup', 'ctrl' ] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_via_keys',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = [ 'two', 'star', 'wheel_route',
                                                                                'wheel_idle' ] ) ) )

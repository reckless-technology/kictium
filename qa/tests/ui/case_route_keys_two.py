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
The routing keys of #218, piece 2, each in the context it acts in, on a small board of its own (four pads of one net, a
differential pair of two pads a side and one long track):

- `subnet`: a route from a pad of a net with three other pads heads for the nearest, and the leading ratsnest line shows
  it. Shift+T makes the next nearest the target, as often as pressed and round again; Shift+C turns the swapping off, when
  Shift+T does nothing, and on again. With no route running, Shift+C is still clear highlight.
- `pair`: a pair routed from the pads of the differential pair says its gap and where it came from in the heads-up
  display. Shift+6 steps the gap alone and Shift+B the width and gap together, and neither does anything routing a single
  track.
- `miter`: the length tuner on the long track, with the pattern being sized: 1 and 2 step the miter, the corner radius.

Each case runs one scenario (--scenario), in an editor of its own.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Pixels of the board's pads in the editor's window, from the capture of the board at the start: the pads of the net BUS
# (the start pad first, then the three it can head for), the pads of the pair, and the long track
PAD_START = ( 271, 248 )
ROUTE_END = ( 330, 330 )
PAD_PAIR_P = ( 207, 696 )
PAD_PAIR_N = ( 207, 734 )
TRACK_POINT = ( 300, 824 )
TRACK_OTHER = ( 560, 790 )

SUBNET_REGION = ( 140, 230, 520, 300 )
HUD_REGION = ( 38, 110, 520, 190 )
TUNER_REGION = ( 140, 700, 720, 200 )


def start_tool( session, keys ):
    """Start a routing tool by its key sequence, waiting for the tool's prompt."""
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcbnew_tool_message' ) )
    session.key( *keys )
    session.wait_for_change( session.region( 'pcbnew_tool_message' ), idle )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'route_keys_two.kicad_pcb' )

    if arguments.scenario == 'subnet':
        subnet( session )
    elif arguments.scenario == 'pair':
        pair( session )
    else:
        miter( session )


def subnet( session ):
    session.move( *PAD_START )
    session.wait_idle()
    start_tool( session, ( 'p', 't' ) )
    session.click( *PAD_START )
    session.carry( PAD_START, ROUTE_END )
    session.wait_idle()
    session.check_picture( 'first_target', SUBNET_REGION )
    first = session.capture( 'first', SUBNET_REGION )

    for step in ( 'second', 'third' ):
        session.key( 'shift+t' )
        session.wait_idle()
        session.check_picture( step + '_target', SUBNET_REGION )

    # Round again, the nearest is the target once more
    session.key( 'shift+t' )
    session.wait_idle()
    session.check( not session.pictures_differ( first, session.capture( 'round', SUBNET_REGION ) ),
                   'the fourth swap did not come round to the nearest' )

    # With swapping off, a swap changes nothing, and turning it on again lets it
    session.key( 'shift+c' )
    session.wait_idle()
    session.key( 'shift+t' )
    session.wait_idle()
    session.check( not session.pictures_differ( first, session.capture( 'off', SUBNET_REGION ) ),
                   'a swap changed the target with swapping off' )
    session.key( 'shift+c' )
    session.wait_idle()
    session.key( 'shift+t' )
    session.wait_idle()
    session.check( session.pictures_differ( first, session.capture( 'on', SUBNET_REGION ) ),
                   'a swap changed nothing with swapping on' )

    # Drop the route and the tool: with no route, Shift+C is clear highlight, which has nothing to clear and so changes
    # nothing, and the swap key does nothing at all
    session.key( 'Escape' )
    session.wait_idle()
    idle = session.capture( 'no_route', SUBNET_REGION )
    session.key( 'shift+c' )
    session.key( 'shift+t' )
    session.wait_idle()
    session.check( not session.pictures_differ( idle, session.capture( 'no_route_after', SUBNET_REGION ) ),
                   'Shift+C or Shift+T changed the board with no route running' )


def pair( session ):
    session.move( *PAD_PAIR_P )
    session.wait_idle()
    start_tool( session, ( 'u', 'i' ) )
    session.click( *PAD_PAIR_P )
    session.carry( PAD_PAIR_P, ( PAD_PAIR_P[0] + 30, PAD_PAIR_P[1] ) )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'net_class', HUD_REGION )
    start = session.capture( 'start', HUD_REGION )

    # The gap alone: the net class's, then the list's, with the width kept
    session.key( 'shift+6' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'gap_one', HUD_REGION )
    session.key( 'shift+6' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'gap_two', HUD_REGION )
    session.key( 'shift+6' )
    session.wait_idle( HUD_REGION )
    session.check( not session.pictures_differ( start, session.capture( 'gap_round', HUD_REGION ) ),
                   'the gap did not come round to the net class' )

    # The width and gap together, through the pair sizes
    session.key( 'shift+b' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'sizes_one', HUD_REGION )
    session.key( 'shift+b' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'sizes_two', HUD_REGION )
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle()

    # Routing a single track, neither key does anything
    start_tool( session, ( 'p', 't' ) )
    session.click( *PAD_PAIR_N )
    session.carry( PAD_PAIR_N, ( PAD_PAIR_N[0] + 30, PAD_PAIR_N[1] ) )
    session.wait_idle( HUD_REGION )
    single = session.capture( 'single', HUD_REGION )
    session.key( 'shift+6' )
    session.key( 'shift+b' )
    session.wait_idle( HUD_REGION )
    session.check( not session.pictures_differ( single, session.capture( 'single_after', HUD_REGION ) ),
                   'a pair key changed a single track route' )


def miter( session ):
    session.move( *TRACK_POINT )
    session.wait_idle()
    start_tool( session, ( 'u', 'r' ) )

    # The tuner picks the track under the pointer, so the pointer arrives on it and rests before the click
    session.carry( ( TRACK_POINT[0], TRACK_POINT[1] + 30 ), TRACK_POINT )
    session.wait_idle()
    session.click( *TRACK_POINT )
    session.carry( TRACK_POINT, TRACK_OTHER )
    session.wait_idle()
    session.check_picture( 'default', TUNER_REGION, threshold = 40 )
    start = session.capture( 'start', TUNER_REGION )

    # 1 takes the miter down to nothing, square corners, and 2 up to the most there is
    for _ in range( 8 ):
        session.key( '1' )

    session.wait_idle()
    session.check_picture( 'square', TUNER_REGION, threshold = 40 )
    square = session.capture( 'square_now', TUNER_REGION )
    session.check( session.pictures_differ( start, square ), 'the miter down changed nothing' )

    for _ in range( 10 ):
        session.key( '2' )

    session.wait_idle()
    session.check_picture( 'round', TUNER_REGION, threshold = 40 )
    session.check( session.pictures_differ( square, session.capture( 'round_now', TUNER_REGION ) ),
                   'the miter up changed nothing' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_keys_two',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = [ 'subnet', 'pair', 'miter' ] ),
                                demo = 'route_keys_two' ) )

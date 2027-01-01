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
Leaving a route (#1137): Esc, or starting another tool, drops only the piece on the cursor and keeps what was already
placed with a click. The board is saved and read from the file, on the small board of route_keys_two (four pads of the
net BUS, a differential pair and a long track of the net TUNE).

Each case runs one scenario (--scenario), in an editor of its own:

- `shove`, `walkaround`, `highlight`: two clicks, the pointer carried further, Esc. The two segments placed are on the
  board, nothing of the piece on the cursor is, and one undo takes both away. In shove mode the piece on the cursor
  pushed the long track, which goes back.
- `loop_shove`, `loop_walkaround`, `loop_highlight`: a track already joins two pads; a second route between them is
  placed with two clicks and the pointer is put on the far pad, where loop removal would take the first track out. Esc
  keeps the first track, as the loop was never made.
- `via_placed`, `via_on_cursor`: a via placed with a click stays, one only on the cursor does not.
- `pair`: a differential pair keeps what was placed, and one undo takes all of it away.
- `tool`: starting another tool keeps what was placed.
- `untouched`: Esc before any click, or after every placed segment was taken back, leaves the board unmodified.

Every scenario also checks that the router ran with the time limit the harness sets, as its trace says (#1151).
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.routing import start_tool

# The board's millimeters in the editor's window: the pad J1 at (110, 110) mm and the pixels per millimeter
PIXELS_PER_MM = 12.35
ORIGIN = ( 280, 256 )
ORIGIN_MM = ( 110.0, 110.0 )

# The router's mode as pns.json holds it
MODES = { 'highlight': 0, 'shove': 1, 'walkaround': 2 }

# The long track of the net TUNE, as route_keys_two's board has it
TUNE = [ ( ( 105.0, 155.0 ), ( 155.0, 155.0 ) ) ]

# The part of the board where the long track is
TUNE_REGION = ( 140, 750, 700, 130 )

START = re.compile( r'\(start ([-\d.]+) ([-\d.]+)\)' )
END = re.compile( r'\(end ([-\d.]+) ([-\d.]+)\)' )
AT = re.compile( r'\(at ([-\d.]+) ([-\d.]+)\)' )
LAYER = re.compile( r'\(layer "([^"]+)"\)' )
# A saved board names a segment's net; the demo's own older form, not yet saved, numbers it in a table of names
NET = re.compile( r'\(net (?:"([^"]*)"|(\d+))\)' )
NET_TABLE = re.compile( r'\(net (\d+) "([^"]*)"\)' )
LIMIT = re.compile( r'move time limit (\d+) ms' )

# How far a snapped point may be from the pixel it was clicked at
TOLERANCE_MM = 0.7


def px( x, y ):
    """The window pixel of a point of the board given in millimeters."""
    return ( round( ORIGIN[0] + ( x - ORIGIN_MM[0] ) * PIXELS_PER_MM ),
             round( ORIGIN[1] + ( y - ORIGIN_MM[1] ) * PIXELS_PER_MM ) )


def point_of( pattern, form ):
    x, y = pattern.search( form ).groups()
    return ( float( x ), float( y ) )


def net_of( form, table ):
    name, number = NET.search( form ).groups()
    return name if number is None else table[number]


def read_board( session ):
    """
    The board file's segments, as a list of ( start, end, layer, net ), and its vias, as a list of ( point, net ).
    """
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        text = handle.read()

    flat = re.sub( r'\s*\n\s*', ' ', text )
    flat = re.sub( r'\((segment|via|arc|footprint|zone|gr_\w+)\b', r'\n(\1', flat )

    table = dict( NET_TABLE.findall( flat ) )
    segments = []
    vias = []

    for line in flat.split( '\n' ):
        if line.startswith( '(segment' ):
            segments.append( ( point_of( START, line ), point_of( END, line ), LAYER.search( line ).group( 1 ),
                               net_of( line, table ) ) )
        elif line.startswith( '(via' ):
            vias.append( ( point_of( AT, line ), net_of( line, table ) ) )

    return segments, vias


def save( session ):
    """Save the board, if the editor says it is modified, and read it back."""
    session.wait_editor_quiet()

    if re.search( r'^\*', session.window_title() ):
        session.key( 'ctrl+s' )
        session.wait_no_title( r'^\*', 30 )
        session.wait_idle()

    return read_board( session )


def is_near( point, mm ):
    return abs( point[0] - mm[0] ) <= TOLERANCE_MM and abs( point[1] - mm[1] ) <= TOLERANCE_MM


def has_end_at( segments, mm ):
    return any( is_near( segment[0], mm ) or is_near( segment[1], mm ) for segment in segments )


def of_net( segments, net ):
    return [ segment for segment in segments if segment[3] == net ]


def check_path( session, segments, points, what ):
    """
    Check that `segments` are the path through `points` and nothing else: every point is an end of one of them, and no
    end is outside the box the points span.
    """
    for point in points:
        session.check( has_end_at( segments, point ), '%s: nothing ends at %r: %r' % ( what, point, segments ) )

    low = ( min( p[0] for p in points ) - TOLERANCE_MM, min( p[1] for p in points ) - TOLERANCE_MM )
    high = ( max( p[0] for p in points ) + TOLERANCE_MM, max( p[1] for p in points ) + TOLERANCE_MM )

    for segment in segments:
        for end in segment[0:2]:
            session.check( low[0] <= end[0] <= high[0] and low[1] <= end[1] <= high[1],
                           '%s: a segment goes past what was placed, to %r' % ( what, end ) )


def check_tune( session, segments ):
    found = sorted( ( s[0], s[1] ) for s in of_net( segments, 'TUNE' ) )
    session.check( found == TUNE, 'the long track is not where it was: %r' % found )


def route( session, start, keys, clicks, hover ):
    """Start the tool with `keys` at the board point `start`, place at each of `clicks`, and carry to `hover`."""
    session.move( *px( *start ) )
    session.wait_idle()
    start_tool( session, keys )
    session.click( *px( *start ) )
    last = start

    for point in clicks:
        session.carry( px( *last ), px( *point ) )
        session.wait_idle()
        session.click( *px( *point ) )
        session.wait_idle()
        last = point

    session.carry( px( *last ), px( *hover ) )
    session.wait_idle()


def leave( session ):
    """Esc, which ends the route; the tool stays."""
    session.key( 'Escape' )
    session.wait_idle()


def undo_once( session ):
    """End the tool and undo once; return the board as saved after it."""
    session.key( 'Escape' )
    session.wait_idle()
    session.key( 'ctrl+z' )
    session.wait_idle()
    return save( session )


J1 = ( 110.0, 110.0 )
J2 = ( 125.0, 110.0 )
J3 = ( 110.0, 130.0 )


def modes( session, mode ):
    """Two clicks and Esc, with the piece on the cursor across the long track in shove mode."""
    first, second = ( 118.0, 130.0 ), ( 118.0, 142.0 )
    session.move( 800, 500 )
    untouched = session.capture( 'untouched', TUNE_REGION )
    route( session, J3, ( 'p', 't' ), ( first, second ), ( 130.0, 154.9 ) )

    if mode == 'shove':
        session.check( session.pictures_differ( untouched, session.capture( 'hover', TUNE_REGION ) ),
                       'the piece on the cursor did not push the long track, so the case tests nothing' )

    leave( session )
    segments, vias = save( session )
    kept = of_net( segments, 'BUS' )
    check_path( session, kept, ( J3, first, second ), 'after Esc' )
    session.check( not vias, 'there is a via: %r' % vias )
    check_tune( session, segments )

    segments, _ = undo_once( session )
    session.check( not of_net( segments, 'BUS' ), 'one undo left %r' % of_net( segments, 'BUS' ) )


def loop( session ):
    """A second route between two joined pads, left with the pointer on the far pad."""
    route( session, J1, ( 'p', 't' ), (), J2 )
    session.click( *px( *J2 ) )
    session.wait_idle()
    leave( session )
    session.key( 'Escape' )
    session.wait_idle()
    segments, _ = save( session )
    first_track = sorted( ( s[0], s[1] ) for s in of_net( segments, 'BUS' ) )
    session.check( bool( first_track ), 'no first track was routed' )

    first, second = ( 110.0, 116.0 ), ( 125.0, 116.0 )
    route( session, J1, ( 'p', 't' ), ( first, second ), J2 )
    leave( session )
    segments, _ = save( session )
    now = sorted( ( s[0], s[1] ) for s in of_net( segments, 'BUS' ) )
    session.check( all( segment in now for segment in first_track ),
                   'Esc took out the first track: %r is not all in %r' % ( first_track, now ) )
    kept = [ s for s in of_net( segments, 'BUS' ) if ( s[0], s[1] ) not in first_track ]
    check_path( session, kept, ( J1, first, second ), 'after Esc' )


def via( session, is_placed ):
    """numpad * puts a via on the cursor on the other layer; a click places it."""
    first, second = ( 118.0, 130.0 ), ( 118.0, 142.0 )
    session.move( *px( *J3 ) )
    session.wait_idle()
    start_tool( session, ( 'p', 't' ) )
    session.click( *px( *J3 ) )
    session.carry( px( *J3 ), px( *first ) )
    session.wait_idle()
    session.click( *px( *first ) )
    session.wait_idle()
    session.carry( px( *first ), px( *second ) )
    session.key( 'KP_Multiply' )
    session.wait_idle()

    if is_placed:
        session.click( *px( *second ) )
        session.wait_idle()
        session.carry( px( *second ), px( 128.0, 142.0 ) )
        session.wait_idle()

    leave( session )
    segments, vias = save( session )

    if is_placed:
        session.check( len( vias ) == 1 and is_near( vias[0][0], second ), 'the placed via is not kept: %r' % vias )
        check_path( session, of_net( segments, 'BUS' ), ( J3, first, second ), 'after Esc' )
    else:
        session.check( not vias, 'a via only on the cursor was kept: %r' % vias )
        check_path( session, of_net( segments, 'BUS' ), ( J3, first ), 'after Esc' )


def pair( session ):
    """A differential pair, two clicks and Esc."""
    start_p = ( 105.0, 145.0 )
    session.move( *px( *start_p ) )
    session.wait_idle()
    start_tool( session, ( 'u', 'i' ) )
    session.click( *px( *start_p ) )
    first, second, hover = ( 114.0, 145.0 ), ( 122.0, 145.0 ), ( 134.0, 138.0 )
    last = start_p

    for point in ( first, second ):
        session.carry( px( *last ), px( *point ) )
        session.wait_idle()
        session.click( *px( *point ) )
        session.wait_idle()
        last = point

    session.carry( px( *last ), px( *hover ) )
    session.wait_idle()
    leave( session )
    segments, _ = save( session )

    for net in ( 'DP+', 'DP-' ):
        kept = of_net( segments, net )
        session.check( bool( kept ), 'nothing of %s was kept' % net )
        reach = max( max( s[0][0], s[1][0] ) for s in kept )
        session.check( 118.0 < reach < 123.5, '%s reaches x = %.2f, not the second click' % ( net, reach ) )

    check_tune( session, segments )

    segments, _ = undo_once( session )
    left = of_net( segments, 'DP+' ) + of_net( segments, 'DP-' )
    session.check( not left, 'one undo left %r' % left )


def tool( session ):
    """Ctrl+Shift+M starts the measure tool in the middle of a route."""
    first, second = ( 118.0, 130.0 ), ( 118.0, 142.0 )
    route( session, J3, ( 'p', 't' ), ( first, second ), ( 130.0, 142.0 ) )
    session.key( 'ctrl+shift+m' )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()
    segments, _ = save( session )
    check_path( session, of_net( segments, 'BUS' ), ( J3, first, second ), 'after the measure tool' )


def untouched( session ):
    """Esc with nothing placed, and with everything placed taken back."""
    route( session, J3, ( 'p', 't' ), (), ( 118.0, 130.0 ) )
    leave( session )
    session.wait_no_title( r'^\*' )
    session.key( 'Escape' )
    session.wait_idle()

    route( session, J3, ( 'p', 't' ), ( ( 118.0, 130.0 ), ), ( 118.0, 142.0 ) )
    session.key( 'BackSpace' )
    session.wait_idle()
    leave( session )
    session.check( not re.search( r'^\*', session.window_title() ),
                   'the board is modified, though nothing was left placed' )


def check_time_limit( session ):
    """Every step the router took had the harness's lifted limit (write_settings), not the editor's 1 s (#1151)."""
    with open( session.editor_log, 'r', errors = 'replace' ) as handle:
        limits = set( LIMIT.findall( handle.read() ) )

    session.check( limits == { str( harness.ROUTER_TIME_LIMIT_MS ) },
                   'the router ran with the time limits %s, in ms' % sorted( limits ) )


SCENARIOS = [ 'shove', 'walkaround', 'highlight', 'loop_shove', 'loop_walkaround', 'loop_highlight', 'via_placed',
              'via_on_cursor', 'pair', 'tool', 'untouched' ]


def case( session, arguments ):
    scenario = arguments.scenario
    mode = scenario.split( '_' )[-1]
    mode = mode if mode in MODES else 'shove'
    # The router says in its trace which time limit each of its steps has (#1151)
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = 'KICAD_PNS_LIMITS'
    session.start_editor( 'pcb', project_file = 'route_keys_two.kicad_pcb',
                          extra_editor = { 'tools': { 'pns': { 'mode': MODES[mode] } } } )

    # The board is saved from the start, so what is saved later differs from it only by what the router made
    session.wait_no_title( r'^\*' )

    if scenario in MODES:
        modes( session, mode )
    elif scenario.startswith( 'loop_' ):
        loop( session )
    elif scenario.startswith( 'via_' ):
        via( session, scenario == 'via_placed' )
    elif scenario == 'pair':
        pair( session )
    elif scenario == 'tool':
        tool( session )
    else:
        untouched( session )

    check_time_limit( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_escape',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = SCENARIOS ),
                                demo = 'route_keys_two' ) )

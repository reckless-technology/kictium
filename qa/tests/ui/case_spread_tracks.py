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
Ways the Spread Tracks tool (`U` `S`) ended the editor (#1138), on a small board of its own: three parallel tracks,
a line on a drawing layer and a zone. The three tracks are selected by a box, the tool is started, and the middle track
is picked. The editor must still be there, and spreading must still work.

Each case runs one scenario (--scenario), in an editor of its own:

- `undo_picking`: `Ctrl+Z` before the track is picked, with a deleted line to undo: the line comes back, and the tracks
  can still be picked and spread.
- `undo_spreading`: `Ctrl+Z` while the tracks are being spread does nothing; the spread goes on.
- `fill`: `B` (fill all zones) while the tracks are being spread is refused; the spread goes on.
- `shift_click`: Shift turns snapping off, so a click on the track takes the grid point beside it as the start;
  nothing can be spread from there, and the pointer carried on changes nothing.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.routing import start_tool

# The corners of the box around the three tracks, and points on the middle track and the line: pixels of the editor's
# window at the fit of this board
BOX_START = ( 233, 335 )
BOX_END = ( 809, 486 )
PICK = ( 527, 419 )
SPREAD_TO = ( 626, 400 )
SPREAD_ON = ( 666, 400 )
LINE_POINT = ( 527, 256 )

SEGMENT = re.compile( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)' )

SCENARIOS = [ 'undo_picking', 'undo_spreading', 'fill', 'shift_click' ]


def read_board( session ):
    """The board file's text and its segments."""
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        text = handle.read()

    return text, sorted( SEGMENT.findall( re.sub( r'\s*\n\s*', ' ', text ) ) )


def save( session ):
    before = os.stat( session.project_path ).st_mtime_ns
    session.wait_title( r'^\*' )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.stat( session.project_path ).st_mtime_ns != before, 30, 'the board to be saved' )
    session.wait_no_title( r'^\*', 30 )
    session.wait_idle()
    return read_board( session )


def alive( session, after ):
    session.wait_editor_quiet()
    session.check( session.editor.poll() is None, 'the editor ended %s' % after )


def case( session, arguments ):
    scenario = arguments.scenario

    # 1 mm, so that the spread moves the tracks either side of the one picked
    session.start_editor( 'pcb', project_file = 'spread_tracks.kicad_pcb',
                          extra_editor = { 'tools': { 'pns': { 'spread_tracks_distance': 1000000 } } } )
    _, untouched = read_board( session )

    if scenario.startswith( 'undo_' ):
        # Something to undo: a line, deleted
        session.click( *LINE_POINT )
        session.wait_idle()
        session.key( 'Delete' )
        session.wait_title( r'^\*' )
        session.wait_idle()

    session.drag( *BOX_START, *BOX_END )
    session.wait_idle()
    start_tool( session, ( 'u', 's' ) )

    if scenario == 'undo_picking':
        session.key( 'ctrl+z' )
        alive( session, 'at Ctrl+Z before a track was picked' )
        session.wait_idle()

    session.move( *PICK )
    session.wait_idle()

    if scenario == 'shift_click':
        # The tracks are off the grid: with Shift held as the pointer comes, the start is the grid point beside the track
        session._run( [ 'xdotool', 'keydown', 'shift' ] )

        try:
            session.move( PICK[0] + 12, PICK[1] )
            session.move( *PICK )
            session.wait_idle()
            session.click( *PICK )
        finally:
            session._run( [ 'xdotool', 'keyup', 'shift' ] )

        alive( session, 'at the Shift click' )
    else:
        session.click( *PICK )

    session.wait_idle()
    session.carry( PICK, SPREAD_TO )
    alive( session, 'as the pointer was carried on' )

    if scenario == 'undo_spreading':
        session.key( 'ctrl+z' )
    elif scenario == 'fill':
        session.key( 'b' )

    session.carry( SPREAD_TO, SPREAD_ON )
    alive( session, 'as the spread went on' )
    session.wait_idle()
    session.click( *SPREAD_ON )
    alive( session, 'at the click that ends the spread' )
    session.wait_idle()

    if scenario == 'shift_click':
        session.key( 'Escape' )
        session.wait_idle()
        session.check( not re.search( r'^\*', session.window_title() ), 'a click beside the track changed the board' )
        return

    text, segments = save( session )
    session.check( segments != untouched, 'the spread moved nothing' )

    if scenario == 'undo_picking':
        session.check( 'Dwgs.User' in re.findall( r'\(gr_line.*?\(layer "([^"]+)"', text, re.S ),
                       'the undo did not bring the line back' )
    elif scenario == 'undo_spreading':
        session.check( 'Dwgs.User' not in re.findall( r'\(gr_line.*?\(layer "([^"]+)"', text, re.S ),
                       'Ctrl+Z undid in the middle of the spread' )
    elif scenario == 'fill':
        session.check( '(filled_polygon' not in text, 'the zones were filled in the middle of the spread' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'spread_tracks',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = SCENARIOS ),
                                demo = 'spread_tracks' ) )

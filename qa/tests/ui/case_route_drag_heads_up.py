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
The heads-up display's drag line while the router slides a track (#514). In Route Single Track with no route running
(its key starts one, which Esc ends), `M` `D` (Drag) on the long track of route_keys_two's board starts the router's
drag (ROUTER_TOOL::performDragging), and the pointer pulls the track off its line:

- while dragging, the display's text reaches at least one and a half rows lower than with the pointer at the same place
  and no drag: the net the drag highlights adds one row, so only the two drag lines can do that;
- at a second place the display's last two rows, the drag lines, differ from what they were at the first: the line is
  filled on every move (the length changes as the track is pulled), not only when the drag starts;
- Esc ends the drag and the display is as it was with no drag, so the line is cleared at the end.

The drag is started from the keyboard, so no button is held and no press can be read as a long press (#910). That is
the router tool's own drag (performDragging). A mouse drag of a track runs InlineDrag, which fills and clears the line
in the same way; it has no case here, because a held button is what #910 is about, so it rests on reading the code. The
values the line shows, move by move, are the router-level tests' (qa_pcb's HeadsUpDrag).
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The long track of route_keys_two's board (case_route_keys_two.py), and two places below it that the drag pulls it to
TRACK_POINT = ( 300, 811 )
FIRST_PULL = ( 300, 831 )
SECOND_PULL = ( 300, 851 )

# The heads-up display at the canvas's top left, tall enough for the cursor's lines, the highlighted net's line and the
# two drag lines below them
HUD_REGION = ( 38, 110, 620, 240 )

# One line of the display, in screen pixels: a 9.5 px glyph drawn 1.4 times as tall, and a 3 px gap
# (pcb/widgets/pcb_heads_up.cpp)
ROW_PIXELS = 16.3

# Every line of the display starts at its left edge, so its text is measured in a strip that wide, clear of the board
# beside the panel (whose pads are as light as the text)
TEXT_STRIP = 100

TRIMMED = re.compile( r' (\d+)x(\d+) \d+x\d+\+(\d+)\+(\d+) ' )


def text_bottom( session, picture ):
    """
    How far down the picture of the display its text reaches, in pixels: the lowest row of the text, which is light on
    a dark panel over a dark canvas and dark on a light one, in the strip at the panel's left where every line starts.
    """
    corner = float( session._run( [ 'convert', picture, '-crop', '4x4+2+2', '-colorspace', 'gray', '-format',
                                    '%[fx:mean]', 'info:' ] ).stdout.decode().strip() )
    command = [ 'convert', picture, '-crop', '%dx%d+0+0' % ( TEXT_STRIP, HUD_REGION[3] ), '+repage', '-colorspace',
                'gray' ]

    if corner > 0.5:
        command.append( '-negate' )

    found = TRIMMED.search( session._run( command + [ '-threshold', '75%', '-trim', 'info:' ] ).stdout.decode() )
    session.check( found, 'no text found in ' + os.path.basename( picture ) )
    return int( found.group( 4 ) ) + int( found.group( 2 ) )


def last_rows( session, picture, rows, name ):
    """The picture of the display's last rows of text, as a file of its own."""
    # The same height for every picture, so that any two can be compared
    height = int( rows * ROW_PIXELS ) + 4
    top = max( 0, text_bottom( session, picture ) + 2 - height )
    path = os.path.join( session.work_dir, '%s.%s.png' % ( session.case_name, name ) )
    session._run( [ 'convert', picture, '-crop', '%dx%d+0+%d' % ( HUD_REGION[2], height, top ), '+repage', path ] )
    return path


def start_tool( session ):
    """Route Single Track, waiting for the tool's prompt; no route is started."""
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()


def rest_at( session, point, name ):
    """The display with the pointer resting at the point, and no drag."""
    session.move( *point )
    session.wait_idle( HUD_REGION )
    return session.capture( name, HUD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'route_keys_two.kicad_pcb' )

    # The tool is started away from the track. Its key starts a route where the pointer rests, and Esc ends that route
    # and leaves the tool running (performRouting), whose display then has no routing lines
    session.move( 700, 990 )
    start_tool( session )
    routing = session.capture( 'routing', HUD_REGION )
    session.key( 'Escape' )
    session.wait_idle( HUD_REGION )
    session.check( text_bottom( session, session.capture( 'not_routing', HUD_REGION ) )
                   < text_bottom( session, routing ) - 1.5 * ROW_PIXELS,
                   'Esc did not end the route the tool started' )

    plain_first = rest_at( session, FIRST_PULL, 'plain_first' )
    plain_second = rest_at( session, SECOND_PULL, 'plain_second' )

    # The drag starts at the pointer, so the pointer rests on the track for the keys
    session.move( *TRACK_POINT )
    session.wait_idle()
    session.key( 'm', 'd' )
    session.wait_idle()
    session.carry( TRACK_POINT, FIRST_PULL )
    session.wait_idle( HUD_REGION )
    dragging_first = session.capture( 'dragging_first', HUD_REGION )

    session.check( session.pictures_differ( plain_first, dragging_first ),
                   'the display said nothing more while dragging than with no drag' )

    # The drag lines, below the net the drag highlights: the highlight alone is one row more
    plain_bottom = text_bottom( session, plain_first )
    dragging_bottom = text_bottom( session, dragging_first )
    session.check( dragging_bottom - plain_bottom >= 1.5 * ROW_PIXELS,
                   'the display had no drag lines: its text reached %d px down while dragging and %d px with no drag'
                   % ( dragging_bottom, plain_bottom ) )

    session.carry( FIRST_PULL, SECOND_PULL )
    session.wait_idle( HUD_REGION )
    dragging_second = session.capture( 'dragging_second', HUD_REGION )

    session.check( session.pictures_differ( plain_second, dragging_second ),
                   'at the second place, the display said nothing more while dragging than with no drag' )
    session.check( session.pictures_differ( dragging_first, dragging_second ),
                   'the display did not change as the drag moved' )

    # The drag lines themselves follow the move: the track is longer at the second place
    session.check( session.pictures_differ( last_rows( session, dragging_first, 2, 'lines_first' ),
                                            last_rows( session, dragging_second, 2, 'lines_second' ) ),
                   'the drag lines were the same at both places: they were not filled on the move' )

    # Esc ends the drag where it is and puts the track back; the display is as it was with no drag
    session.key( 'Escape' )
    session.wait_idle( HUD_REGION )
    ended = session.capture( 'ended', HUD_REGION )

    session.check( not session.pictures_differ( plain_second, ended ),
                   'the drag line was still shown after the drag ended' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_drag_heads_up', demo = 'route_keys_two' ) )

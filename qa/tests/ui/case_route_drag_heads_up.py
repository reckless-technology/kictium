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
The heads-up display's drag line while the router slides a track (#514). In Route Single Track with no route running,
`M` `D` (Drag) on the long track of route_keys_two's board starts the router's drag (ROUTER_TOOL::performDragging), and
the pointer pulls the track off its line:

- while dragging, the display says more than it does with the pointer at the same place and no drag: the drag line, and
  the net the drag highlights;
- at a second place the display is captured again, and the drag line follows: it differs from the first;
- Esc ends the drag and the display is as it was with no drag, so the line is cleared at the end.

The drag is started from the keyboard, so no button is held and no press can be read as a long press (#910). The values
the line shows, move by move, are the router-level tests' (qa_pcb's HeadsUpDrag).
"""

import os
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

    # The tool is started away from the track, so that its key does not start a route on it
    session.move( 700, 990 )
    start_tool( session )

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

    session.carry( FIRST_PULL, SECOND_PULL )
    session.wait_idle( HUD_REGION )
    dragging_second = session.capture( 'dragging_second', HUD_REGION )

    session.check( session.pictures_differ( plain_second, dragging_second ),
                   'at the second place, the display said nothing more while dragging than with no drag' )
    session.check( session.pictures_differ( dragging_first, dragging_second ),
                   'the display did not change as the drag moved' )

    # Esc ends the drag where it is and puts the track back; the display is as it was with no drag
    session.key( 'Escape' )
    session.wait_idle( HUD_REGION )
    ended = session.capture( 'ended', HUD_REGION )

    session.check( not session.pictures_differ( plain_second, ended ),
                   'the drag line was still shown after the drag ended' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_drag_heads_up' ) )

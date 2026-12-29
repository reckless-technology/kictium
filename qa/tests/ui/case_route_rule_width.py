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
A route keeps to the board's custom rules (#1140). The demo board gets a rule that prefers 0.3 mm tracks, against the
net class's 0.5 mm. The route key starts a route at the pointer, in empty space; a segment is fixed, then the apostrophe
key picks the next via size, which makes the router work the sizes out again while the track width is still left to the
rules, and the route is finished. Every new segment must be the rule's width.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

from case_route_via_keys import END_POINT, FIRST_POINT, START_PAD, VIA_POINT

RULES = '(version 1)\n(rule all (constraint track_width (opt 0.3mm)))\n'

SEGMENT = re.compile( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)\s+\(width ([-\d.]+)\)' )


def segments( session ):
    """The board file's segments, as ( start x, y, end x, y, width )."""
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        text = handle.read()

    return { match.groups() for match in SEGMENT.finditer( re.sub( r'\s*\n\s*', ' ', text ) ) }


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcb' )

    # The demo is converted when it is saved: save it first, so that what is read later differs only by the route
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.path.getsize( session.project_path ) > 0 and segments( session ), 30,
                      'the board to be saved' )
    session.wait_idle()
    baseline = segments( session )

    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()
    session.click( *START_PAD )
    session.carry( START_PAD, FIRST_POINT )
    session.click( *FIRST_POINT )
    session.carry( FIRST_POINT, VIA_POINT )
    session.key( 'apostrophe' )
    session.wait_idle()
    session.carry( VIA_POINT, END_POINT )
    session.double_click( *END_POINT )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()

    new = segments( session ) - baseline
    widths = sorted( { segment[4] for segment in new } )
    session.check( len( new ) >= 2, 'the route has %d new segments' % len( new ) )
    session.check( widths == [ '0.3' ], 'the new segments are %r mm wide, not the rule\'s 0.3 mm' % widths )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_rule_width' ) )

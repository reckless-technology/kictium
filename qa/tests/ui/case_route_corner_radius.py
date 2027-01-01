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
The corner radius keys while routing (R15, #530), on a route from a pad to a point right of and below it, whose one
corner takes an arc:

- in a 45 degree mitered mode a key changes nothing of the route and the routing line says which modes have a radius;
- in the arc mode `<`, `<`, `>` and `,` leave a radius one step short of a multiple of ten steps;
- the radius is the session's: a route canceled and laid again, with no key pressed, is saved with that arc.
"""

import math
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.routing import END_POINT, START_PAD, start_tool

ROUTE_REGION = ( 100, 485, 180, 75 )
# The heads-up display down to its routing lines, which say the radius, and the notice under them
HUD_REGION = ( 40, 140, 500, 220 )

# One step of the keys and ten, in millimeters, in the units the editor starts with
STEPS = { 'metric': 0.025, 'inch': 0.0254 }

ARC = re.compile( r'\(arc\s*\(start ([-\d.]+) ([-\d.]+)\)\s*\(mid ([-\d.]+) ([-\d.]+)\)\s*'
                  r'\(end ([-\d.]+) ([-\d.]+)\)' )


def arcs_of( session ):
    with open( session.project_path, encoding = 'utf-8' ) as board:
        return set( ARC.findall( board.read() ) )


def radius_of( arc ):
    """The radius of the circle through an arc's start, middle and end."""
    ax, ay, bx, by, cx, cy = ( float( value ) for value in arc )
    a = math.hypot( bx - cx, by - cy )
    b = math.hypot( ax - cx, ay - cy )
    c = math.hypot( ax - bx, ay - by )
    twice_area = abs( ( bx - ax ) * ( cy - ay ) - ( cx - ax ) * ( by - ay ) )
    return a * b * c / ( 2 * twice_area )


def press( session, *keys ):
    for key in keys:
        session.key( key )
        session.wait_idle()


def lay_route( session ):
    """Route Single Track with the pointer on the pad, which starts a route there, then lay it to END_POINT."""
    session.move( *START_PAD )
    start_tool( session, ( 'p', 't' ) )
    session.carry( START_PAD, END_POINT )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()
    arcs_before = arcs_of( session )

    lay_route( session )
    mitered = session.capture( 'mitered', ROUTE_REGION )
    press( session, 'comma' )
    session.check( not session.pictures_differ( mitered, session.capture( 'mitered_key', ROUTE_REGION ) ),
                   'the key changed a route whose corner has no arc' )
    session.check_picture( 'hud_no_radius', HUD_REGION )

    # Shift+Space: the next corner mode, 45 degree with arcs, whose radius is the largest that fits
    press( session, 'shift+space' )
    largest = session.capture( 'largest', ROUTE_REGION )
    session.check( session.pictures_differ( mitered, largest ), 'Shift+Space did not round the corner' )

    # Growing with no radius set changes nothing
    press( session, 'period', 'shift+period' )
    session.check( not session.pictures_differ( largest, session.capture( 'grown', ROUTE_REGION ) ),
                   'growing an unset radius changed the route' )

    press( session, 'shift+comma', 'shift+comma', 'shift+period', 'comma' )
    smaller = session.capture( 'smaller', ROUTE_REGION )
    session.check( session.pictures_differ( largest, smaller ), 'the keys did not make the arc smaller' )
    session.check_picture( 'hud_radius', HUD_REGION )

    # A radius key keeps the shape of the route: the posture it is shown in, whatever Space asked for meanwhile
    press( session, 'space' )
    flipped = session.capture( 'flipped', ROUTE_REGION )
    session.check( session.pictures_differ( smaller, flipped ), 'Space did not flip a route with a set radius' )
    press( session, 'shift+comma', 'shift+period', 'comma' )
    keyed = session.capture( 'flipped_keys', ROUTE_REGION )
    session.check( session.compare_files( keyed, flipped ) < 200, 'a radius key changed the posture of the route' )
    press( session, 'space' )

    # Cancel the route and leave the tool; the next route has the radius already
    press( session, 'Escape', 'Escape' )
    lay_route( session )
    session.check( not session.pictures_differ( smaller, session.capture( 'again', ROUTE_REGION ) ),
                   'a new route did not keep the radius' )
    session.double_click( *END_POINT )
    session.wait_idle()
    press( session, 'Escape', 'ctrl+s' )

    arcs = arcs_of( session ) - arcs_before
    session.check( len( arcs ) == 1, 'the route has %d new arcs, not one' % len( arcs ) )

    radius = radius_of( next( iter( arcs ) ) )
    fits = [ name for name, step in STEPS.items() if abs( radius / step % 10 - 9 ) < 0.1 ]
    session.check( len( fits ) == 1, 'the arc radius %.4f mm is not one step short of ten steps' % radius )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_corner_radius' ) )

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
The via type chosen with `6` carries to the layer changes after it (#1109), on route_via_type's four-layer board, whose
outer dielectrics are prepreg and whose middle one is core.

A route from J1 changes layer with numpad `+` to the first inner layer: the via on the cursor is a through via, `6`
makes it blind, and a click places it. The next `+`, through the core to the second inner layer, puts a buried via on
the cursor (blind and buried are one choice). A second route, from J3, changes layer the same way and gets a blind via
with no key pressed. The saved board gives each via's type, and the heads-up display's routing lines, between the vias
of the first route, name the type the next layer change would give.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions on the zoomed-to-fit board in the 1600x1000 window (12.8 px a millimeter): the pads J1 and J3, at
# (110, 130) and (110, 145) mm, and the points to their right that each route goes through, at these x
FIRST_ROUTE_Y = 491
SECOND_ROUTE_Y = 683
PAD_X = 271
FIRST_X = 340
VIA_X = 420
INNER_X = 500
SECOND_VIA_X = 580
END_X = 660

# The heads-up display at the canvas's top left
HUD_REGION = ( 38, 110, 520, 215 )

VIA = re.compile( r'\(via(?: (blind|buried|micro))?\s+\(at ([-\d.]+) ([-\d.]+)\).*?\(layers "([^"]+)" "([^"]+)"\)',
                  re.DOTALL )


def saved_vias( session ):
    """The saved board's vias, from left to right and top to bottom, as ( type, layer, layer )."""
    with open( session.project_path, 'r', errors = 'replace' ) as handle:
        text = handle.read()

    found = [ ( float( match.group( 3 ) ), float( match.group( 2 ) ),
                ( match.group( 1 ) or 'through', match.group( 4 ), match.group( 5 ) ) )
              for match in VIA.finditer( text ) ]

    return [ via for _, _, via in sorted( found ) ]


def start_route( session, y ):
    """Route Single Track from the pad at `y`, with the first segment fixed and the cursor at the via's point."""
    session.move( PAD_X, y )
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( 'p', 't' )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()
    session.carry( ( PAD_X, y ), ( FIRST_X, y ) )
    session.click( FIRST_X, y )
    session.carry( ( FIRST_X, y ), ( VIA_X, y ) )
    session.wait_idle()


def press( session, key ):
    session.key( key )
    session.wait_idle()


def place( session, x, y, next_x ):
    """Click to place what is on the cursor at ( x, y ), and go on to next_x."""
    session.click( x, y )
    session.wait_idle()
    session.carry( ( x, y ), ( next_x, y ) )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'route_via_type.kicad_pcb' )

    # The first route: a through via by default, made blind with 6
    y = FIRST_ROUTE_Y
    start_route( session, y )
    session.check_picture( 'no_choice', HUD_REGION )
    press( session, 'KP_Add' )
    session.check_picture( 'through_on_cursor', HUD_REGION )
    press( session, '6' )
    session.check_picture( 'blind_on_cursor', HUD_REGION )
    place( session, VIA_X, y, INNER_X )

    # On the inner layer with no via on the cursor, the line names the next layer change's type: blind, back out
    session.check_picture( 'next_is_blind', HUD_REGION )

    # The next layer change goes through the core: the chosen type's buried name
    session.click( INNER_X, y )
    session.wait_idle()
    session.carry( ( INNER_X, y ), ( SECOND_VIA_X, y ) )
    press( session, 'KP_Add' )
    session.check_picture( 'buried_on_cursor', HUD_REGION )
    place( session, SECOND_VIA_X, y, END_X )
    session.double_click( END_X, y )
    session.wait_idle()

    # Leave the route tool, so that the second route is a new run of the command
    press( session, 'Escape' )

    # A second route, with no via key but the layer change
    y = SECOND_ROUTE_Y
    start_route( session, y )
    session.check_picture( 'new_route', HUD_REGION )
    press( session, 'KP_Add' )
    place( session, VIA_X, y, INNER_X )
    session.double_click( INNER_X, y )
    session.wait_idle()
    session.key( 'Escape' )
    press( session, 'ctrl+s' )
    session.wait_no_title( r'^\*' )

    vias = saved_vias( session )
    session.check( vias == [ ( 'blind', 'F.Cu', 'In1.Cu' ), ( 'buried', 'In1.Cu', 'In2.Cu' ),
                             ( 'blind', 'F.Cu', 'In1.Cu' ) ],
                   'the saved vias are not the first route\'s blind and buried and the second route\'s blind: %s'
                   % ( vias, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_via_type', demo = 'route_via_type' ) )

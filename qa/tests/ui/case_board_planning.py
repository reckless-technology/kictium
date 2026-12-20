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
Board Planning Mode: key 1 draws the board as a solid region with the footprints and tracks ghosted on it, and the layer
tab bar keeps only the edge and mechanical layers; key 2 puts the layers back exactly as they were, and does nothing
when the editor is not in planning mode. The region, the ghosts and the canvas are told apart by luminance alone, which
the case measures on the picture (the contrast ratio of each pair), never by hue. While a route is being laid key 1 is
the router's look-ahead and the editor does not enter planning mode.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = harness.CanvasTop( 36, 150, 980, 728 )
TABS_REGION = ( 36, 905, 1000, 36 )
LAYER_BOX_REGION = ( 700, 66, 260, 38 )

REGION_PIXEL = ( 300, 700 )   # on the board, clear of everything on it
GHOST_PIXEL = ( 244, 504 )    # in the middle of a pad
OUTSIDE_PIXEL = ( 30, 880 )   # beside the board, on the canvas

MINIMUM_CONTRAST = 4.5


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'board_shape.kicad_pcb' )
    layout = session.capture( 'layout', BOARD_REGION )
    layout_tabs = session.capture( 'layout_tabs', TABS_REGION )
    layout_layer = session.capture( 'layout_layer', LAYER_BOX_REGION )

    # 2 with nothing to leave changes nothing
    session.key( '2' )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( layout, session.capture( 'two_idle', BOARD_REGION ) ),
                   '2 changed the view although the editor was not in planning mode' )

    # 1: the planning view
    session.key( '1' )
    session.wait_for_change( TABS_REGION, layout_tabs )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'planning', BOARD_REGION )
    session.check_picture( 'planning_tabs', TABS_REGION )

    region, ghost, outside = [ session.pixel( *point ) for point in ( REGION_PIXEL, GHOST_PIXEL, OUTSIDE_PIXEL ) ]
    session.check( harness.contrast_ratio( region, outside ) >= MINIMUM_CONTRAST,
                   'the board region %r is not set apart from the canvas %r by luminance (%.2f)'
                   % ( region, outside, harness.contrast_ratio( region, outside ) ) )
    session.check( harness.contrast_ratio( region, ghost ) >= MINIMUM_CONTRAST,
                   'the ghosts %r are not set apart from the region %r by luminance (%.2f)'
                   % ( ghost, region, harness.contrast_ratio( region, ghost ) ) )

    # 1 again keeps what the first entry saved
    session.key( '1' )
    session.wait_idle( BOARD_REGION )

    # 2: the layers, the active layer and the picture are as they were
    planning_tabs = session.capture( 'planning_again', TABS_REGION )
    session.key( '2' )
    session.wait_for_change( TABS_REGION, planning_tabs )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( layout_tabs, session.capture( 'back_tabs', TABS_REGION ) ),
                   'the layer tabs did not come back' )
    session.check( not session.pictures_differ( layout_layer, session.capture( 'back_layer', LAYER_BOX_REGION ) ),
                   'the active layer did not come back' )
    session.check( not session.pictures_differ( layout, session.capture( 'back', BOARD_REGION ) ),
                   'the board did not come back as it was' )

    # While routing, 1 is the router's and planning mode is not entered
    session.key( 'p', 't' )
    session.wait_editor_quiet()
    session.key( '1' )
    session.wait_idle( TABS_REGION )
    session.check( not session.pictures_differ( layout_tabs, session.capture( 'routing_tabs', TABS_REGION ) ),
                   '1 entered planning mode while routing' )
    session.key( 'Escape' )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_planning', demo = 'board_shape' ) )

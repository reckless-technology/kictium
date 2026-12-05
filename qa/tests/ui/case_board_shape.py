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
Design > Board Shape (D S): Define from Selected Objects (D S D) makes the clicked rectangle the board shape on
Edge.Cuts, replacing the old outline; Define Board Cutout (D S C) makes the clicked circle a cutout beside it; Create
Primitives From Board Shape (D S P) copies the shape to Dwgs.User; with nothing selected D S D says so and changes
nothing. Each is read back from the saved file, and the board is photographed after the first two.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = harness.CanvasTop( 36, 150, 980, 728 )
INFOBAR_REGION = harness.CanvasTop( 36, 100, 1000, 100 )

# Screen positions on the zoomed-to-fit test board in the 1600x1000 window
RECTANGLE_EDGE = ( 126, 500 )    # on the left edge of the drawn rectangle (Dwgs.User), clear of everything else
CIRCLE_EDGE = ( 586, 315 )       # on the right edge of the drawn circle


def edge_shapes( session ):
    """The ( kind, start ) of every shape on Edge.Cuts in the saved board, in file order."""
    path = os.path.join( session.project_directory, 'board_shape.kicad_pcb' )

    with open( path ) as board_file:
        text = board_file.read()

    shapes = []

    for match in re.finditer( r'\(gr_(rect|circle)\s+\((?:start|center) ([-\d.]+) ([-\d.]+)\).*?\(layer "([^"]+)"\)', text,
                              re.DOTALL ):
        shapes.append( ( match.group( 1 ), match.group( 4 ), float( match.group( 2 ) ), float( match.group( 3 ) ) ) )

    return shapes


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*' )
    session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )
    session.check( session.read_editor_settings( 'pcbnew' ) is not None, 'no settings' )

    # Nothing selected: D S D says so, and the board is not modified
    session.key( 'd', 's', 'd' )
    session.wait_idle( INFOBAR_REGION )
    session.check_picture( 'nothing_selected', INFOBAR_REGION )
    session.check( not session.window_title().startswith( '*' ), 'the board changed with nothing selected' )

    # The rectangle becomes the board shape; the old outline goes
    session.click( *RECTANGLE_EDGE )
    session.wait_idle( BOARD_REGION )
    session.key( 'd', 's', 'd' )
    session.wait_title( r'^\*' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'defined', BOARD_REGION )
    save( session )
    shapes = edge_shapes( session )
    session.check( [ s for s in shapes if s[1] == 'Edge.Cuts' ] == [ ( 'rect', 'Edge.Cuts', 103.0, 103.0 ) ],
                   'Edge.Cuts is not the drawn rectangle alone: %r' % ( shapes, ) )

    # Undo puts the old outline back
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    save( session )
    session.check( ( 'rect', 'Edge.Cuts', 100.0, 100.0 ) in edge_shapes( session ), 'undo did not restore the outline' )
    session.key( 'ctrl+y' )
    session.wait_idle( BOARD_REGION )

    # The circle becomes a cutout
    session.key( 'Escape' )
    session.click( *CIRCLE_EDGE )
    session.wait_idle( BOARD_REGION )
    session.key( 'd', 's', 'c' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'cutout', BOARD_REGION )
    save( session )
    on_edge = [ s[0] for s in edge_shapes( session ) if s[1] == 'Edge.Cuts' ]
    session.check( sorted( on_edge ) == [ 'circle', 'rect' ], 'the cutout is not on Edge.Cuts: %r' % ( on_edge, ) )

    # The primitives: copies of both on Dwgs.User
    session.key( 'Escape' )
    session.key( 'd', 's', 'p' )
    session.wait_idle( BOARD_REGION )
    save( session )
    shapes = edge_shapes( session )
    session.check( len( [ s for s in shapes if s[1] == 'Edge.Cuts' ] ) == 2, 'the copy changed Edge.Cuts: %r' % ( shapes, ) )
    session.check( len( [ s for s in shapes if s[1] == 'Dwgs.User' ] ) == 2, 'two copies were not made: %r' % ( shapes, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_shape', demo = 'board_shape' ) )

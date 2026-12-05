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
The Design menu in Board Planning Mode (#292): Redefine Board Shape (D R) draws a polygon that replaces every shape on
Edge.Cuts, in one undo step, and Esc gives it up; Edit Board Shape (D D) selects the shape so that a corner can be
dragged; Move Board Shape (D M) moves the shape and nothing else. D R is the rules editor again with the 2D layout (the
menu is photographed in both). Each result is read back from the saved file.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 150, 980, 760 )
CANVAS_REGION = ( 40, 120, 1000, 800 )
MENU_POINT = ( 700, 300 )

# The three corners of the new board shape, in screen positions on the zoomed-to-fit board
CORNERS = [ ( 300, 350 ), ( 800, 350 ), ( 550, 600 ) ]   # 45 degrees apart: the polygon tool adds no leader corner
CLOSING_CLICK = CORNERS[ 2 ]


def saved_board( session ):
    with open( os.path.join( session.project_directory, 'board_shape.kicad_pcb' ) ) as board_file:
        return board_file.read()


def edge_cuts( session ):
    """( kind, points ) of every shape on Edge.Cuts in the saved board: a polygon's corners, a rectangle's start."""
    shapes = []

    for match in re.finditer( r'\((gr_poly|gr_rect|gr_circle|gr_line|gr_arc)\b(.*?)\(layer "([^"]+)"\)', saved_board( session ),
                              re.DOTALL ):
        if match.group( 3 ) != 'Edge.Cuts':
            continue

        if match.group( 1 ) == 'gr_poly':
            points = [ ( float( x ), float( y ) ) for x, y in re.findall( r'\(xy ([-\d.]+) ([-\d.]+)\)', match.group( 2 ) ) ]
        else:
            points = [ ( float( x ), float( y ) ) for x, y in re.findall( r'\((?:start|center) ([-\d.]+) ([-\d.]+)\)',
                                                                         match.group( 2 ) ) ]

        shapes.append( ( match.group( 1 ), points ) )

    return shapes


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*' )
    session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )

    original = edge_cuts( session )
    session.check( [ kind for kind, points in original ] == [ 'gr_rect' ], 'the demo board has not got its one rectangle on Edge.Cuts: %r' % ( original, ) )

    # The 2D layout's Design menu has the rules editor at D R
    session.move( *MENU_POINT )
    session.key( 'd' )
    session.wait_idle( CANVAS_REGION )
    session.check_picture( 'design_menu_2d', CANVAS_REGION )
    session.key( 'Escape' )
    session.wait_idle( CANVAS_REGION )

    # Planning mode: the Design menu changes
    session.key( '1' )
    session.wait_idle( CANVAS_REGION )
    session.key( 'd' )
    session.wait_idle( CANVAS_REGION )
    session.check_picture( 'design_menu_planning', CANVAS_REGION )
    session.key( 'Escape' )
    session.wait_idle( CANVAS_REGION )

    # D R: three corners and a double click on the last one; the polygon replaces the rectangle
    session.key( 'd', 'r' )
    session.wait_idle( BOARD_REGION )
    session.click( *CORNERS[ 0 ] )
    session.click( *CORNERS[ 1 ] )
    session.double_click( *CLOSING_CLICK )
    session.wait_title( r'^\*' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'redefined', BOARD_REGION )
    save( session )

    shapes = edge_cuts( session )
    session.check( len( shapes ) == 1 and shapes[ 0 ][ 0 ] == 'gr_poly' and len( shapes[ 0 ][ 1 ] ) == 3,
                   'Edge.Cuts is not the one triangle: %r' % ( shapes, ) )
    triangle = shapes[ 0 ][ 1 ]

    # One undo brings the rectangle back, and redo the triangle
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    save( session )
    session.check( edge_cuts( session ) == original, 'undo did not bring back the rectangle: %r' % ( edge_cuts( session ), ) )
    session.key( 'ctrl+y' )
    session.wait_idle( BOARD_REGION )

    # D D selects the shape: its corners show to drag
    session.key( 'Escape' )
    session.key( 'd', 'd' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'edit_corners', BOARD_REGION )
    session.drag( CORNERS[ 0 ][ 0 ], CORNERS[ 0 ][ 1 ], CORNERS[ 0 ][ 0 ], CORNERS[ 0 ][ 1 ] - 100 )
    session.wait_idle( BOARD_REGION )
    save( session )
    edited = edge_cuts( session )[ 0 ][ 1 ]
    session.check( edited != triangle and len( edited ) == 3, 'dragging a corner did not edit the shape: %r' % ( edited, ) )
    session.check( edited[ 1 ] == triangle[ 1 ] and edited[ 2 ] == triangle[ 2 ], 'the other corners moved: %r' % ( edited, ) )

    # D M moves the whole shape, and nothing else
    session.key( 'Escape' )
    session.move( 500, 500 )
    session.key( 'd', 'm' )
    session.wait_editor_quiet()
    session.carry( ( 500, 500 ), ( 600, 450 ) )
    session.click( 600, 450 )
    session.wait_idle( BOARD_REGION )
    save( session )
    moved = edge_cuts( session )
    session.check( len( moved ) == 1 and moved[ 0 ][ 1 ] != edited, 'the shape did not move: %r' % ( moved, ) )
    session.check( abs( ( moved[ 0 ][ 1 ][ 1 ][ 0 ] - edited[ 1 ][ 0 ] ) - ( moved[ 0 ][ 1 ][ 2 ][ 0 ] - edited[ 2 ][ 0 ] ) ) < 1e-6,
                   'the shape did not move as one: %r against %r' % ( moved, edited ) )
    session.check_picture( 'moved', BOARD_REGION )

    # Esc gives a redefinition up and changes nothing: the board is saved, a corner is clicked, and Esc twice ends it
    session.key( 'Escape' )
    session.key( 'd', 'r' )
    session.wait_idle( BOARD_REGION )
    session.click( *CORNERS[ 0 ] )
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )
    session.check( not session.window_title().startswith( '*' ), 'a redefinition that was given up changed the board' )

    # 2 gives D R back to the rules editor
    session.key( 'Escape' )
    session.key( '2' )
    session.wait_idle( CANVAS_REGION )
    session.move( *MENU_POINT )
    session.key( 'd' )
    session.wait_idle( CANVAS_REGION )
    session.check_picture( 'design_menu_2d_again', CANVAS_REGION )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_planning_shape', demo = 'board_shape' ) )

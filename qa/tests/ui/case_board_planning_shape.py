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


def show_design_menu( session, known ):
    """
    Press D alone and wait for the menu: it opens when the key sequence's hint delay (300 ms) has run out, a moment
    that a loaded machine moves, so the screen is not judged until the menu's window is up.
    """
    session.key( 'd' )
    session.wait_for_popup( known )
    session.wait_idle( CANVAS_REGION )


def close_design_menu( session, known ):
    """Press Esc and wait for the menu's window to be gone."""
    session.key( 'Escape' )
    session.wait_for_popup_gone( known )
    session.wait_idle( CANVAS_REGION )


def chord( session, known, *keys ):
    """
    Press the keys of a sequence (D then R) with no pause between them, so that the hint delay cannot run out between
    two of them: the key sender can be left waiting for a processor for longer than 300 ms on a loaded machine, and
    the menu then opens and takes the second key (#712). The editor has handled them, and no menu is open, when this
    returns.
    """
    session.key( *keys, delay_ms = 0 )
    session.wait_input_handled()
    session.wait_for_popup_gone( known )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'board_shape.kicad_pcb' )

    original = edge_cuts( session )
    session.check( [ kind for kind, points in original ] == [ 'gr_rect' ], 'the demo board has not got its one rectangle on Edge.Cuts: %r' % ( original, ) )

    known = { window[0] for window in session.mapped_windows() }

    # The 2D layout's Design menu has the rules editor at D R
    session.move( *MENU_POINT )
    show_design_menu( session, known )
    session.check_picture( 'design_menu_2d', CANVAS_REGION )
    close_design_menu( session, known )

    # Planning mode: the Design menu changes
    session.key( '1' )
    session.wait_idle( CANVAS_REGION )
    show_design_menu( session, known )
    session.check_picture( 'design_menu_planning', CANVAS_REGION )
    close_design_menu( session, known )

    # D R: three corners and a double click on the last one; the polygon replaces the rectangle
    chord( session, known, 'd', 'r' )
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
    chord( session, known, 'd', 'd' )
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
    chord( session, known, 'd', 'm' )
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
    chord( session, known, 'd', 'r' )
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
    show_design_menu( session, known )
    session.check_picture( 'design_menu_2d_again', CANVAS_REGION )
    close_design_menu( session, known )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_planning_shape', demo = 'board_shape' ) )

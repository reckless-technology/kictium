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
3D Layout Mode in the PCB editor's Board tab. 3 shows the board in 3D in place of the 2D canvas, in the same window:
no other top-level window opens. An orbit drag turns the 3D view; 2 shows the 2D canvas again as it was left, and 3
shows the 3D view again with the camera where the orbit left it. A part deleted while the 2D canvas is shown is gone
from the 3D view the next time 3 shows it, and the view's own keys (0, the top view) reach it.

The 3D view is software-rendered here (Mesa), and a picture of it is only compared with another taken in the same run,
never with a stored one. Nothing here judges how the 3D view looks.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The heads-up display at the 2D canvas's top left, in the canvas picture's own coordinates. It shows where the pointer
# last was over the canvas, which the canvas reads again when it is shown, so it is no part of the view being kept.
HEADS_UP_MASK = ( 0, 0, 420, 110 )


def top_level_windows( session ):
    """
    The editor process's mapped top-level windows. There is no window manager, so they are the children of the root;
    the search also reports the root itself, which is left out.
    """
    root = session._run( [ 'xwininfo', '-root' ], check = False ).stdout.decode()
    root_id = int( re.search( r'Window id: (0x[0-9a-fA-F]+)', root ).group( 1 ), 16 )
    result = session._run( [ 'xdotool', 'search', '--onlyvisible', '--maxdepth', '1', '--pid',
                             str( session.editor.pid ), '--name', '' ], check = False )
    return [ int( line ) for line in result.stdout.decode().split() if int( line ) != root_id ]


def park_pointer( session, canvas ):
    """Put the pointer on the empty end of the tab strip, off both canvases, so neither draws a hover or a cursor."""
    x, y, width, height = canvas
    session.move( x + width - 40, y - session.canvas_shift( 'pcbnew' ) // 2 )


def switch( session, key, region, baseline, description ):
    """Press a mode key and wait for the board's region to change from the baseline and settle."""
    started = time.monotonic()
    session.key( key )

    try:
        session.wait_for_change( region, baseline, timeout = 60 )
    except harness.CaseFailure:
        raise harness.CaseFailure( '%s: the board did not change after %s' % ( description, key ) )

    elapsed = time.monotonic() - started
    session.wait_idle( region )
    return elapsed


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    title = session.window_title()
    canvas = session.canvas_rectangle()
    region = canvas

    windows_before = top_level_windows( session )
    session.check( len( windows_before ) == 1, 'expected one top-level window before 3, found %d' % len( windows_before ) )

    park_pointer( session, canvas )
    session.wait_idle( region )
    board_2d = session.capture( 'board_2d', region )

    # 3 shows the board in 3D in the Board tab: the same window, and no other
    first_change = switch( session, '3', region, board_2d, '3D Layout Mode' )
    print( 'the first 3 changed the board region after %.1f s (software GL, polled every 0.2 s)' % first_change )

    view_3d = session.capture( 'view_3d', region )
    windows_after = top_level_windows( session )
    session.check( windows_after == windows_before,
                   '3 changed the top-level windows: %s before, %s after' % ( windows_before, windows_after ) )
    session.check( not session.search_windows( '3D Viewer' ), '3 opened the 3D Viewer window' )
    session.check( session.window_title() == title, 'the title changed to %r after 3' % session.window_title() )

    # An orbit turns the 3D view
    x, y, width, height = canvas
    center_x, center_y = x + width // 2, y + height // 2
    session.drag( center_x - 70, center_y - 30, center_x + 70, center_y + 30, button = 3, modifier = 'shift' )
    park_pointer( session, canvas )
    session.wait_idle( region )
    orbited = session.capture( 'orbited', region )
    session.check( session.pictures_differ( view_3d, orbited ), 'the orbit drag did not change the 3D view' )

    # 2 shows the 2D canvas again, as it was left
    switch( session, '2', region, orbited, '2D Layout Mode' )
    board_2d_again = session.capture( 'board_2d_again', region )
    session.check( not session.pictures_differ( board_2d, board_2d_again, masks = [ HEADS_UP_MASK ] ),
                   '2 did not show the 2D canvas as it was before 3' )
    session.check( top_level_windows( session ) == windows_before, 'the top-level windows changed after 2' )

    # 3 again shows the 3D view with the camera the orbit left
    switch( session, '3', region, board_2d_again, '3D Layout Mode again' )
    shown_again = session.capture( 'shown_again', region )
    session.check( not session.pictures_differ( orbited, shown_again ), 'the camera was not kept: the 3D view changed' )

    # An edit made while the 2D canvas is shown reaches the 3D view when it is next shown: U3 is deleted
    switch( session, '2', region, shown_again, 'back to 2D for the edit' )
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.wait_idle( region )
    session.key( 'Delete' )
    session.wait_title( r'^\*', 15 )
    park_pointer( session, canvas )
    session.wait_idle( region )
    edited_2d = session.capture( 'edited_2d', region )

    switch( session, '3', region, edited_2d, '3D Layout Mode after the edit' )
    edited_3d = session.capture( 'edited_3d', region )
    session.check( session.pictures_differ( shown_again, edited_3d ),
                   'the part deleted in 2D is still in the 3D view: the edit did not reach it' )
    session.check( top_level_windows( session ) == windows_before, 'the top-level windows changed after the edit' )

    # The 3D view's own keys reach it: 0 turns it to the top view
    session.key( '0' )

    try:
        session.wait_for_change( region, edited_3d, timeout = 30 )
    except harness.CaseFailure:
        raise harness.CaseFailure( '0 did not turn the 3D view to the top' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'docked_3d' ) )

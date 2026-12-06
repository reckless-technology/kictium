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
View > Full Screen, Alt+F5 (#217), in the PCB editor and the schematic editor: the window is made smaller first (there is
no window manager, so it keeps what it is given), Alt+F5 takes it to the whole screen, and Alt+F5 again brings back the
size it had. The View menu is captured with its Full Screen entry.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SMALL = ( 1200, 800 )
SCREEN = ( 1600, 1000 )


def is_close( size, wanted ):
    """Whether a window is the wanted size, give or take the pixel of border the X server adds."""
    return abs( size[0] - wanted[0] ) <= 2 and abs( size[1] - wanted[1] ) <= 2


def press_until( session, window, wanted, description ):
    """
    Press Alt+F5 and wait for the window to take the wanted size. The schematic editor sometimes takes the very first
    key after its window is up without acting on it (seen one run in three), so a press that changed nothing in 6 s is
    repeated once.
    """
    start = session.window_size( window )
    session.key( 'alt+F5' )

    try:
        harness.wait_for( lambda: session.window_size( window ) != start, 6, description )
    except harness.CaseFailure:
        session.key( 'alt+F5' )

    harness.wait_for( lambda: is_close( session.window_size( window ), wanted ), 15,
                      '%s (the window is %r)' % ( description, session.window_size( window ) ) )


def toggle_and_check( session, editor ):
    session.start_editor( editor )
    window = session.window_id

    session._run( [ 'xdotool', 'windowsize', '--sync', str( window ), str( SMALL[0] ), str( SMALL[1] ) ] )
    harness.wait_for( lambda: is_close( session.window_size( window ), SMALL ), 15, 'the window to take its small size' )
    session.wait_idle( None )

    # A click and Escape give the canvas the focus
    session.click( *session.position( editor, 'footprint_click' if editor == 'pcbnew' else 'symbol_click' ) )
    session.key( 'Escape' )
    session.wait_idle( None )

    # Alt+F5: the window fills the screen
    press_until( session, window, SCREEN, '%s to go full screen' % editor )
    session.wait_idle( None )
    # the version string in the sheet's title block changes with every commit
    masks = [ ( 845, 740, 360, 72 ) ] if editor == 'eeschema' else []
    session.check_picture( '%s_full_screen' % editor, None, masks = masks )

    # Alt+F5 again: the size it had
    press_until( session, window, SMALL, '%s to leave full screen' % editor )


def extra_arguments( parser ):
    parser.add_argument( '--editor', choices = [ 'pcbnew', 'eeschema' ], required = True )


def case( session, arguments ):
    toggle_and_check( session, arguments.editor )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'full_screen', extra_arguments ) )

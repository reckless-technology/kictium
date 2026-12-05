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
Ctrl+G opens Altium's modal Cartesian Grid Editor in the PCB editor (#292): the name, Step X and Step Y with the link
button, the style, color and multiplier with Reset to Default, Lighter and Darker, and OK, Cancel and Apply. A step
typed in Step X is the grid on OK (read from the heads-up display), the linked Step Y follows it, unlinked the two are
their own, a bad size is refused with a message and the dialog stays, Esc and Cancel change nothing, and Apply sets the
grid and leaves the dialog open. The style and the multiplier change how the grid is drawn, Lighter and Darker the color
of its swatch, and Reset to Default puts the display back (steps stay).
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = ( 38, 108, 390, 100 )
CANVAS_REGION = ( 40, 120, 1000, 800 )
DIALOG_TITLE = r'^Cartesian Grid Editor'

# Where things are on the dialog, from its top left corner
STEP_X = ( 120, 118 )
LINK = ( 230, 118 )
STEP_Y = ( 380, 118 )
STYLE = ( 150, 185 )
MULTIPLIER = ( 150, 225 )
RESET = ( 82, 266 )
LIGHTER = ( 207, 266 )
DARKER = ( 288, 266 )
APPLY = ( 243, 386 )
OK = ( 425, 386 )
GRID_REGION = ( 60, 700, 400, 190 )   # a stretch of the canvas below the dialog, where the grid shows


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )
    session.move( 500, 450 )
    session.wait_idle( HUD_REGION )
    start_hud = session.capture( 'start_hud', HUD_REGION )

    def open_editor():
        session.check( not session.search_windows( DIALOG_TITLE ), 'a Cartesian Grid Editor is still open' )
        session.key( 'ctrl+g' )
        window = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Cartesian Grid Editor' )[ 0 ]
        session.wait_idle( None )
        return window, session.window_geometry( window )

    def type_text( text ):
        names = { ' ': 'space', '-': 'minus', '.': 'period' }
        session.key( *[ names.get( c, c ) for c in text ], refocus = False )

    def press( window, *keys ):
        """Keys for the dialog: it is given the focus first, which a message box that just closed has not given back."""
        session.key( *keys, window = window )

    def close_editor( window, key ):
        if key == 'OK':
            x, y = session.window_geometry( window )[ :2 ]
            session.click( x + OK[ 0 ], y + OK[ 1 ] )
        else:
            press( window, key )

        harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 15, 'the editor to close' )
        session.wait_idle( HUD_REGION )

    # The dialog as it opens: the title carries the frame's units, Step X has the focus
    window, geometry = open_editor()
    x, y, width, height = geometry
    session.check( 'mm' in session.window_title( window ), 'the title does not carry the units: %s' % session.window_title( window ) )
    session.check_picture( 'dialog', geometry )

    # Esc changes nothing
    type_text( '99' )
    close_editor( window, 'Escape' )
    session.check( not session.pictures_differ( start_hud, session.capture( 'after_escape', HUD_REGION ) ),
                   'Esc changed the grid' )

    # A step typed in Step X is the grid on OK, and Step Y follows it while they are linked
    window, geometry = open_editor()
    press( window, 'ctrl+a' )
    type_text( '50mil' )
    session.wait_idle( geometry )
    session.check_picture( 'step_typed', geometry )
    close_editor( window, 'OK' )
    typed_hud = session.capture( 'typed_hud', HUD_REGION )
    session.check( session.pictures_differ( start_hud, typed_hud ), 'OK did not set the grid' )
    session.check_picture( 'hud_50_mil', HUD_REGION )

    # Unlinked, Y is its own: Apply sets the grid and keeps the dialog open
    window, geometry = open_editor()
    x, y, width, height = geometry
    session.click( x + LINK[ 0 ], y + LINK[ 1 ] )
    session.click( x + STEP_Y[ 0 ], y + STEP_Y[ 1 ] )
    press( window, 'ctrl+a' )
    type_text( '25mil' )
    session.click( x + APPLY[ 0 ], y + APPLY[ 1 ] )
    session.wait_idle( HUD_REGION )
    session.check( session.search_windows( DIALOG_TITLE ), 'Apply closed the dialog' )
    session.check_picture( 'hud_50_by_25_mil', HUD_REGION )
    close_editor( window, 'Escape' )

    # A bad size is refused with a message, and the dialog stays
    window, geometry = open_editor()
    press( window, 'ctrl+a' )
    type_text( 'abc' )
    x, y = session.window_geometry( window )[ :2 ]
    session.click( x + OK[ 0 ], y + OK[ 1 ] )
    message = harness.wait_for( lambda: session.search_windows( r'^Error$' ), 15, 'the error message' )[ 0 ]
    session.key( 'Return', window = message, refocus = False )
    harness.wait_for( lambda: not session.search_windows( r'^Error$' ), 15, 'the message to close' )
    session.wait_idle( None )
    session.check( session.search_windows( DIALOG_TITLE ), 'a bad size closed the dialog' )
    close_editor( window, 'Escape' )

    # The style and the multiplier change how the grid is drawn: lines and every fifth line major, applied at once
    grid_before = session.capture( 'grid_before', GRID_REGION )
    window, geometry = open_editor()
    x, y, width, height = geometry
    session.click( x + STYLE[ 0 ], y + STYLE[ 1 ] )
    session.key( 'Down', 'Return', refocus = False )
    session.wait_idle( geometry )
    session.click( x + MULTIPLIER[ 0 ], y + MULTIPLIER[ 1 ] )
    session.key( 'Up', 'Return', refocus = False )
    session.wait_idle( geometry )
    session.check_picture( 'lines_and_5x', geometry )
    session.click( x + APPLY[ 0 ], y + APPLY[ 1 ] )
    session.wait_idle( GRID_REGION )
    session.check( session.pictures_differ( grid_before, session.capture( 'grid_after', GRID_REGION ) ),
                   'Lines and a multiplier of 5 did not change the grid' )
    session.check_picture( 'canvas_lines', GRID_REGION )
    close_editor( window, 'Escape' )

    # Style, multiplier, Lighter, Darker and Reset to Default
    window, geometry = open_editor()
    x, y, width, height = geometry
    session.check_picture( 'dialog_after_apply', geometry )
    initial = session.capture( 'initial_dialog', geometry )
    session.click( x + LIGHTER[ 0 ], y + LIGHTER[ 1 ] )
    lighter = session.capture( 'lighter_dialog', geometry )
    session.check( session.pictures_differ( initial, lighter ), 'Lighter did not change the swatch' )
    session.click( x + DARKER[ 0 ], y + DARKER[ 1 ] )
    session.click( x + DARKER[ 0 ], y + DARKER[ 1 ] )
    darker = session.capture( 'darker_dialog', geometry )
    session.check( session.pictures_differ( lighter, darker ), 'Darker did not change the swatch' )
    session.click( x + RESET[ 0 ], y + RESET[ 1 ] )
    session.check( session.pictures_differ( initial, session.capture( 'reset_dialog', geometry ) ),
                   'Reset to Default did not put the dots and the 10x back' )
    session.check_picture( 'dialog_after_reset', geometry )
    close_editor( window, 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'cartesian_grid_editor', demo = 'board_shape' ) )

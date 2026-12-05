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
The G list's Snap Grid X and Snap Grid Y submenus (#292): each lists Altium's fourteen steps, with a check mark on the
one the current grid has on that axis, and sets that axis of the current grid and keeps the other. A step chosen on X,
then one on Y, shows in the heads-up display as a grid with two sizes, and the submenus check the step of the axis; a
step on X again keeps Y.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = ( 38, 108, 390, 100 )
MENU_REGION = ( 380, 280, 700, 720 )
MENU_POINT = ( 500, 300 )



def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'board_shape.kicad_pcb' )
    session.move( *MENU_POINT )
    session.wait_idle( HUD_REGION )
    start_hud = session.capture( 'start_hud', HUD_REGION )

    def open_snap_menu( is_y ):
        """The G list with its Snap Grid X (or Y) submenu entered: Up walks back from the top to the bottom item."""
        session.key( 'g' )
        session.wait_idle( MENU_REGION )
        session.key( 'Up', *( [] if is_y else [ 'Up' ] ), refocus = False )
        session.key( 'Right', refocus = False )
        session.wait_idle( MENU_REGION )

    def choose( steps_down ):
        session.key( *( [ 'Down' ] * steps_down ), 'Return', refocus = False )
        session.wait_idle( HUD_REGION )

    # The list: the submenus are the last two items
    session.key( 'g' )
    session.wait_idle( MENU_REGION )
    session.check_picture( 'grid_list', MENU_REGION )
    session.key( 'Escape' )
    session.wait_idle( MENU_REGION )

    # Snap Grid X: the submenu with the current grid's step checked, then 2.54 mm (100 mil), the seventh step
    open_snap_menu( False )
    session.check_picture( 'snap_grid_x_submenu', MENU_REGION )
    choose( 6 )
    x_hud = session.capture( 'x_hud', HUD_REGION )
    session.check( session.pictures_differ( start_hud, x_hud ), 'a step on X did not change the grid' )
    session.check_picture( 'x_set_hud', HUD_REGION )

    # Snap Grid Y: 0.635 mm (25 mil), the fifth step, which keeps X
    open_snap_menu( True )
    choose( 4 )
    session.check( session.pictures_differ( x_hud, session.capture( 'y_hud', HUD_REGION ) ), 'a step on Y did not change the grid' )
    session.check_picture( 'y_set_hud', HUD_REGION )

    # The submenu now checks the steps of the two axes
    open_snap_menu( True )
    session.check_picture( 'snap_grid_y_submenu', MENU_REGION )
    session.key( 'Escape', 'Escape', 'Escape', refocus = False )
    session.wait_idle( MENU_REGION )

    # Another step on X rewrites the grid the first one made: the list of grids does not grow
    open_snap_menu( False )
    choose( 0 )
    session.check_picture( 'x_again_hud', HUD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'snap_grid', demo = 'board_shape' ) )

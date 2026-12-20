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
Keys with the focus inside the Stackup tab's grid (batch 23's Ctrl+Tab rule, #443 piece T3's Ctrl+S, #480). The Stackup
tab is open and a row of its grid has the focus. Ctrl+Tab steps back to the board, whose content is then the picture
taken before the tab was opened, and Ctrl+Tab again raises the Stackup tab, which shows something else. A dielectric
sublayer is added with Add, a grid row is clicked to put the focus back in the grid, and Ctrl+S writes the sublayer to
the board file: the grid does not keep Ctrl+S for itself.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.layer_stack_manager import Manager, ADD, NAME_X


# The heads-up display at the canvas's top left follows the pointer, so it is left out of every comparison
HEADS_UP_DISPLAY = [ ( 0, 0, 400, 100 ) ]


def case( session, arguments ):
    session.start_editor( 'pcb' )
    content = session.canvas_rectangle()
    board_path = os.path.join( session.project_directory, 'pic_programmer.kicad_pcb' )

    def board_text():
        with open( board_path, 'r' ) as handle:
            return handle.read()

    def capture_with_pointer_at_rest( name ):
        # Blank ground below the board, so the canvas has no hover or cursor to draw differently
        session.move( content[ 0 ] + 300, content[ 1 ] + content[ 3 ] - 20 )
        session.wait_idle( content )
        return session.capture( name, content )

    board_before = capture_with_pointer_at_rest( 'board_before' )

    session.key( 'd', 'k' )
    manager = Manager( session, content )
    manager.click( NAME_X, manager.row( 5 ) )
    stackup = session.capture( 'stackup_grid_focused', content )
    session.check( session.pictures_differ( board_before, stackup, masks = HEADS_UP_DISPLAY ),
                   'the Stackup tab looks like the board' )

    # Ctrl+Tab from the grid goes back to the board
    session.key_holding( [ 'ctrl' ], 'Tab' )
    board_after = capture_with_pointer_at_rest( 'board_after' )
    session.check( not session.pictures_differ( board_before, board_after, masks = HEADS_UP_DISPLAY ),
                   'Ctrl+Tab with the focus in the Stackup grid did not return to the board' )

    # And again to the Stackup tab
    session.key_holding( [ 'ctrl' ], 'Tab' )
    session.check( session.pictures_differ( board_before, capture_with_pointer_at_rest( 'stackup_again' ),
                                            masks = HEADS_UP_DISPLAY ),
                   'Ctrl+Tab from the board did not raise the Stackup tab' )

    # Ctrl+S with the focus in the grid saves
    sublayers_before = board_text().count( 'addsublayer' )
    manager.click( NAME_X, manager.row( 5 ) )
    manager.click( *ADD )
    manager.click( NAME_X, manager.row( 5 ) )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: board_text().count( 'addsublayer' ) > sublayers_before, 20,
                      'Ctrl+S with the focus in the Stackup grid to write the sublayer' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'stackup_grid_keys' ) )

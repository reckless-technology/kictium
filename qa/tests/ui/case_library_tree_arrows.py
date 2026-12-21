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
Left and Right in the footprint editor's library tree (#917, route E5), pinned as main has them today. The tree binds a
character hook of its own (`LIB_TREE::onTreeCharHook`) that takes a bare Left or Right typed in the tree: Left collapses
the selected library and Right expands it, and the key is consumed, so that it does not reach the editor's `cursorLeft`
and `cursorRight` actions, which move the canvas cursor by a grid step.

With the "footprints" library selected in the tree by a click and the pointer away from it: Left hides the library's
four footprints, Right shows them again, and the status bar's cursor coordinates do not change. A Left typed with
the focus on the canvas (a click puts it there) does move them, once a footprint is open, so the coordinates would
show a Left that got through.

The tree is compared by pixels between captures of this run, and the coordinates the same way.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor

# The "footprints" library's row in the tree, and the tree's rows (the library and its four footprints)
LIBRARY_ROW = ( 60, 157 )
TREE_ROWS = ( 0, 118, 252, 205 )

# The cursor's coordinates in the status bar
COORDINATES = ( 500, 976, 250, 24 )

# Where the footprint's canvas is clear of the panels
CANVAS_POINT = ( 800, 500 )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    def settled( name, region ):
        session.wait_input_handled()
        return session.capture( name, region )

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    # The library selected by a click, with the pointer away from the tree
    session.click( *LIBRARY_ROW )
    session.move( *CANVAS_POINT )
    expanded = settled( 'tree_expanded', TREE_ROWS )
    coordinates = settled( 'cursor_before', COORDINATES )

    # Left collapses the library
    session.key( 'Left', refocus = False )
    session.wait_for_change( TREE_ROWS, expanded )
    collapsed = settled( 'tree_collapsed', TREE_ROWS )
    session.check_picture( 'tree_collapsed_picture', TREE_ROWS )
    session.check( is_same( coordinates, settled( 'cursor_after_left', COORDINATES ) ),
                   'Left in the tree moved the cursor' )

    # Right expands it again, to the rows it had
    session.key( 'Right', refocus = False )
    session.wait_for_change( TREE_ROWS, collapsed )
    session.check( is_same( expanded, settled( 'tree_expanded_again', TREE_ROWS ) ),
                   'Right in the tree did not show the library as it was' )
    session.check( is_same( coordinates, settled( 'cursor_after_right', COORDINATES ) ),
                   'Right in the tree moved the cursor' )

    # The control: with a footprint open (a double click on its row), a click on the canvas gives it the focus, and a
    # Left typed there moves the cursor
    tab_strip = ( 292, 70, 400, 28 )
    before = session.capture( 'tab_strip_before', tab_strip )
    session.double_click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_for_change( tab_strip, before )
    session.wait_idle()
    session.click( *CANVAS_POINT )
    session.wait_idle()
    placed = settled( 'cursor_placed', COORDINATES )
    session.key( 'Left', refocus = False )
    session.wait_for_change( COORDINATES, placed )

if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'library_tree_arrows' ) )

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
#
"""
The rules editor holds the settings Board Setup's Design Rules pages used to hold (design section 8, piece R10). A fast
D then R opens the editor on the demo, and each page of the Defaults and Limits group is opened through the tree's search
box and captured: Board Minimums, Solder Mask/Paste, Pre-defined Sizes, Teardrops and Length-tuning Patterns. A minimum
is typed on the first page and kept with Apply, and after the board is saved the project holds it. O then W opens the
editor on Pre-defined Sizes, and C then O opens Board Setup, which is captured with its tree open: no Design Rules
branch, no Pre-defined Sizes, Teardrops, Custom Rules or Violation Severity page. A second minimum is typed with the
focus left in its field, and one click on OK closes the editor and applies it (#494).
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_rules_editor import Editor, DIALOG_TITLE, SEARCH, TREE_X, OK, APPLY, CANCEL

BOARD_SETUP_TITLE = r'^Board Setup$'

# The page node is the third row of a tree the search has filtered: the root, the group and the page
PAGE_ROW = 3

KEY_NAMES = { ' ': 'space', '/': 'slash', '-': 'minus', '.': 'period' }

# The editor's pages, by the text that finds each in the tree's search box
PAGES = [ ( 'Board Minimums', 'minimums' ), ( 'Mask/Paste', 'mask_and_paste' ), ( 'Pre-defined', 'predefined_sizes' ),
          ( 'Teardrops', 'teardrops' ), ( 'Length-tuning', 'tuning_patterns' ) ]

# Where the first field of the Board Minimums page is, from the dialog's top left corner
MINIMUM_CLEARANCE = ( 550, 91 )


def open_page( editor, search ):
    """Filter the tree to a page of settings and select it."""
    editor.click( *SEARCH )
    editor.press( 'ctrl+a' )
    editor.session.key( *[ KEY_NAMES.get( c, c ) for c in search ], window = editor.window, refocus = False )
    editor.session.wait_idle( editor.geometry )
    editor.click( TREE_X + 40, editor.tree_row( PAGE_ROW ) )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    project_path = os.path.join( session.project_directory, 'pic_programmer.kicad_pro' )

    def project():
        with open( project_path, 'r' ) as handle:
            return json.load( handle )

    session.key( 'd', 'r' )
    editor = Editor( session )

    for search, picture in PAGES:
        open_page( editor, search )
        editor.picture( 'page_' + picture )

    # A minimum typed on the first page is kept by Apply, and the project holds it once the board is saved
    open_page( editor, 'Board Minimums' )
    editor.click( *MINIMUM_CLEARANCE )
    editor.press( 'ctrl+a' )
    session.key( *[ KEY_NAMES.get( c, c ) for c in '0.15' ], window = editor.window, refocus = False )
    editor.press( 'Tab' )
    editor.picture( 'minimum_typed' )
    editor.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: project()[ 'board' ][ 'design_settings' ][ 'rules' ][ 'min_clearance' ] == 0.15, 15,
                      'the board save to write the minimum' )

    # One OK applies a value still being typed (#494): no Tab, so the field keeps the focus when OK is clicked
    session.key( 'd', 'r' )
    editor = Editor( session )
    open_page( editor, 'Board Minimums' )
    editor.click( *MINIMUM_CLEARANCE )
    editor.press( 'ctrl+a' )
    session.key( *[ KEY_NAMES.get( c, c ) for c in '0.16' ], window = editor.window, refocus = False )
    editor.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close at the first OK' )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: project()[ 'board' ][ 'design_settings' ][ 'rules' ][ 'min_clearance' ] == 0.16, 15,
                      'the board save to write the minimum typed without leaving its field' )

    # O then W opens the editor on the page of favorite widths
    session.key( 'o', 'w' )
    editor = Editor( session )
    editor.picture( 'predefined_sizes_by_key' )
    editor.click( *CANCEL )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )

    # Board Setup has no Design Rules branch any more. C then O is Project > Project Options; D then K is the Layer
    # Stack Manager now (ui_layer_stack_manager)
    session.key( 'c', 'o' )
    setup = harness.wait_for( lambda: session.search_windows( BOARD_SETUP_TITLE ), 15, 'Board Setup' )[0]
    session.wait_idle( None )
    session.check_picture( 'board_setup', session.window_geometry( setup ) )
    session.key( 'Escape', window = setup )
    harness.wait_for( lambda: not session.search_windows( BOARD_SETUP_TITLE ), 10, 'Board Setup to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rules_settings' ) )

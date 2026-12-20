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
The clearance matrix (design sections 3.2 and 6, decision 17, piece R8). A Clearance rule's page has Simple and
Advanced radio buttons and, in Advanced, a triangular matrix of the clearance for each pair of object kinds: Track,
SMD Pad, TH Pad, Via, Copper and Text across and down. The case opens `Clearance_Wide` (0.3 mm), selects Advanced and
types a clearance into the Via row's Track cell. Apply writes a rule of its own named `Clearance_Wide (matrix 1)`,
whose condition names that pair of kinds; the editor opened again shows the value in the same cell. A second cell of the
same value joins that rule (one rule, two pairs), a cell of another value makes a second rule, typing the rule's own
value on its drawing fills every cell and so removes the rules, and Simple writes none.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import rules_editor as editor_case

RULES = '''(version 1)

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))
'''

# Inside the dialog, with the page scrolled down by five wheel clicks so that the matrix is in view
ADVANCED = ( 358, 782 )
SIMPLE = ( 272, 662 )
PAGE_POINT = ( 800, 700 )
RULE_VALUE = ( 519, 526 )
COLUMN_X = { 'track': 383, 'smd': 469, 'th': 555, 'via': 641, 'copper': 727, 'text': 813 }
ROW_Y = { 'track': 721, 'smd': 748, 'th': 775, 'via': 802, 'copper': 829, 'text': 856 }
MATRIX_REGION = ( 260, 640, 620, 250 )

TRACK_VIA = "((A.Type == 'Track' && B.Type == 'Via'))"


def cell_rules( text ):
    """The cell rules of the file: name, minimum in mm and condition."""
    return re.findall( r'\(rule "(Clearance_Wide \(matrix \d+\))"\s+\(constraint clearance \(min ([0-9.]+)mm\)\)\s+'
                       r'\(condition "([^"]+)"\)', text )


def open_rule( editor, tree_row ):
    """Filter the tree to the rule and its cell rules and select the rule: the cell rules, which win, are listed first."""
    editor.click( *editor_case.SEARCH )
    editor.press( 'ctrl+a' )
    editor.type_text( 'Clearance_Wide' )
    editor.session.wait_idle( editor.geometry )
    editor.click( editor_case.TREE_X + 20, editor.tree_row( tree_row ) )


def scroll_to_matrix( editor ):
    editor.session.move( *editor.point( *PAGE_POINT ) )
    editor.session._run( [ 'xdotool', 'click', '--repeat', '5', '5' ] )
    editor.session.wait_idle( editor.geometry )


def type_into_cell( editor, row, column, text ):
    editor.click( COLUMN_X[ column ], ROW_Y[ row ] )
    editor.type_text( text )
    editor.press( 'Return' )


def matrix_picture( editor, name ):
    left, top, width, height = editor.geometry
    editor.session.move( *editor.point( 900, 285 ) )
    editor.session.check_picture( name, ( left + MATRIX_REGION[0], top + MATRIX_REGION[1], MATRIX_REGION[2],
                                          MATRIX_REGION[3] ) )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcb' )

    rules_path = os.path.join( session.project_directory, 'pic_programmer.kicad_dru' )

    def saved():
        with open( rules_path, 'r' ) as handle:
            return handle.read()

    session.key( 'd', 'r' )
    editor = editor_case.Editor( session )
    open_rule( editor, 4 )
    editor.picture( 'simple' )

    # Advanced shows the matrix, every cell the rule's value
    editor.click( *ADVANCED )
    scroll_to_matrix( editor )
    matrix_picture( editor, 'advanced' )

    # A cell edit: the Via row's Track cell
    type_into_cell( editor, 'via', 'track', '0.5' )
    matrix_picture( editor, 'cell_edited' )
    session.check( saved() == RULES, 'the rules file changed before Apply' )

    editor.click( *editor_case.APPLY )
    session.wait_idle( editor.geometry )

    text = saved()
    cells = cell_rules( text )

    session.check( len( cells ) == 1, 'the cell rules are %r in\n%s' % ( cells, text ) )
    session.check( cells[0] == ( 'Clearance_Wide (matrix 1)', '0.5', TRACK_VIA ), 'the cell rule is %r' % ( cells[0], ) )
    session.check( re.search( r'\(rule "?Clearance_Wide"?\s+\(constraint clearance \(min 0\.3mm\)\)\s*\)', text ),
                   'the rule itself changed:\n' + text )

    # The editor shows the rule's cell rule in its table, and opened again the value is in the same cell
    editor.click( *editor_case.OK )
    harness.wait_for( lambda: not session.search_windows( editor_case.DIALOG_TITLE ), 10, 'the editor to close' )
    session.key( 'd', 'r' )
    editor = editor_case.Editor( session )
    open_rule( editor, 5 )
    editor.picture( 'reopened' )
    scroll_to_matrix( editor )
    matrix_picture( editor, 'reopened_matrix' )

    # A second cell of the same value joins the rule; a cell of another value makes a second rule
    type_into_cell( editor, 'via', 'smd', '0.5' )
    type_into_cell( editor, 'text', 'text', '0.4' )
    matrix_picture( editor, 'three_cells' )
    editor.click( *editor_case.APPLY )
    session.wait_idle( editor.geometry )

    cells = cell_rules( saved() )

    session.check( [ name for name, value, condition in cells ] == [ 'Clearance_Wide (matrix 1)',
                                                                       'Clearance_Wide (matrix 2)' ],
                   'the cell rules are %r' % ( cells, ) )
    session.check( [ value for name, value, condition in cells ] == [ '0.4', '0.5' ], 'the values are %r' % ( cells, ) )
    session.check( cells[1][2].count( '||' ) == 1 and "B.Type == 'Via'" in cells[1][2],
                   'the 0.5 mm cells are not one rule of two pairs: %r' % ( cells[1], ) )

    # The rule's own value on its drawing fills every cell, so no cell differs
    scroll_to_matrix( editor )
    editor.click( *RULE_VALUE )
    editor.press( 'ctrl+a' )
    editor.type_text( '0.25' )
    editor.press( 'Tab' )
    matrix_picture( editor, 'filled' )
    editor.click( *editor_case.APPLY )
    session.wait_idle( editor.geometry )
    session.check( cell_rules( saved() ) == [], 'cell rules are left after every cell took the rule\'s value' )
    session.check( 'min 0.25mm' in saved(), 'the rule\'s own value was not written:\n' + saved() )

    # Simple writes no cell rule. With no cell rule the page opens on Simple.
    editor.click( *ADVANCED )
    scroll_to_matrix( editor )
    type_into_cell( editor, 'copper', 'track', '0.6' )
    editor.click( *editor_case.APPLY )
    session.wait_idle( editor.geometry )
    session.check( len( cell_rules( saved() ) ) == 1, 'the cell was not written' )
    scroll_to_matrix( editor )
    editor.click( *SIMPLE )
    editor.click( *editor_case.APPLY )
    session.wait_idle( editor.geometry )
    session.check( cell_rules( saved() ) == [], 'Simple left cell rules:\n' + saved() )
    editor.picture( 'simple_again' )

    editor.click( *editor_case.OK )
    harness.wait_for( lambda: not session.search_windows( editor_case.DIALOG_TITLE ), 10, 'the editor to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'clearance_matrix' ) )

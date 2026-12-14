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
The Polygon Manager (T G M): the list shows Area beside Name, Net and Layers, then check boxes for Shelved, Modified,
Locked and Ignore On-Line DRC Violations (#298). The demo board's pour is listed as poured: no box ticked. Ticking its
Shelved box shelves it; clearing it brings it back unpoured, which ticks Modified; ticking Locked and Ignore On-Line
DRC Violations ticks them and leaves the rest. The menus under the list (Repour..., Shelving..., Locking...,
Violations...) make the same changes; what they act on is the unit test PolygonPours.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
# Where things are in the dialog, found from what it draws, so the columns' widths (each sized to its header and its
# widest cell) never move a click or the picture. The pour properties' notebook underlines its first tab, selected as
# the manager opens, in the theme's accent, and the list ends left of it; a ticked check box is under 20 pixels wide.
ACCENT = ( 224, 160, 56 )
TAB_UNDERLINE_LENGTH = 100
SEARCH_HEIGHT = 300
LIST_MARGIN = 12

# The list's rules: a line between each two columns, down the header and the rows, and one under the header and each
# row. The rules between columns, left to right, follow Name, Net, Layers, Area, Shelved, Modified, Locked and Ignore
# On-Line DRC Violations. A column is numbered here by the rule on its right, and its box sits midway between that rule
# and the one before.
RULE = ( 59, 57, 54 )
COLUMN_RULE_LENGTH = 40
SHELVED_COLUMN = 4
LOCKED_COLUMN = 6
IGNORE_COLUMN = 7


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.move( 500, 450 )

    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    x, y, width, height = session.window_geometry( dialog )
    window = ( x, y, width, height )

    underlines = session.horizontal_runs( ( x, y, width, SEARCH_HEIGHT ), ACCENT, TAB_UNDERLINE_LENGTH )
    session.check( underlines, 'no selected tab underlined in the Polygon Manager' )
    list_right = underlines[ 0 ][ 0 ] - LIST_MARGIN

    column_rules = session.vertical_runs( ( x, y, list_right - x, SEARCH_HEIGHT ), RULE, COLUMN_RULE_LENGTH )
    rule_xs = sorted( { rule[ 0 ] for rule in column_rules } )
    session.check( len( rule_xs ) >= IGNORE_COLUMN + 1, 'the list has %d rules between columns' % len( rule_xs ) )
    header_top = min( rule[ 1 ] for rule in column_rules )

    # The rules across the Net column, inside the rules either side of it: the header's lower edge (two pixels deep)
    # and the row's, each a line of adjacent rows
    across = rule_xs[ 1 ] - rule_xs[ 0 ] - 3
    row_rules = session.horizontal_runs( ( rule_xs[ 0 ] + 2, header_top, across, SEARCH_HEIGHT ), RULE, across )
    rule_ys = sorted( { rule[ 1 ] for rule in row_rules } )
    rule_lines = [ ys for index, ys in enumerate( rule_ys ) if index == 0 or ys > rule_ys[ index - 1 ] + 1 ]
    session.check( len( rule_lines ) >= 2, 'the list has no rule under its header and its row' )
    row_bottom = rule_lines[ 1 ]
    row_middle = ( rule_lines[ 0 ] + row_bottom ) // 2

    def box( column ):
        """The middle of the row's check box in the column whose right-hand rule is rule_xs[ column ]."""
        return ( ( rule_xs[ column - 1 ] + rule_xs[ column ] ) // 2, row_middle )

    # The whole list's width, its header and its one row
    table = ( x, header_top - 1, list_right - x, row_bottom - header_top + 4 )
    session.check_picture( 'listed', table )

    # the list's one row is the pour: shelve it by its box, and bring it back
    session.click( *box( SHELVED_COLUMN ) )
    session.wait_idle( window )
    session.check_picture( 'shelved', table )

    session.click( *box( SHELVED_COLUMN ) )
    session.wait_idle( window )
    session.check_picture( 'restored', table )

    # lock it and ignore its on-line violations
    session.click( *box( LOCKED_COLUMN ) )
    session.click( *box( IGNORE_COLUMN ) )
    session.wait_idle( window )
    session.check_picture( 'locked', table )

    session.key( 'Escape' )



if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_manager' ) )

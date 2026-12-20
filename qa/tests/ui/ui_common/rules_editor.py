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
The PCB Rules and Constraints Editor, driven in its own coordinates: its rules, its tree and its
buttons, and opening a rule or a page of settings.
"""

import re

import kicad_ui_harness as harness

DIALOG_TITLE = r'^PCB Rules and Constraints Editor \[(mil|mm|in)\]$'

RULES = '''(version 1)

(rule "Clearance_HV"
\t(constraint clearance (min 0.5mm))
\t(condition "A.hasNetclass('HV')"))

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))

(rule "Width_Rail"
\t(constraint track_width (min 0.4mm))
\t(condition "A.hasNetclass('Power')"))

(rule "Hole_Area"
\t(constraint hole_clearance (min 0.4mm))
\t(condition "A.insideArea('Keepout')"))

(rule "Via_Small"
\t(constraint via_diameter (min 0.6mm))
\t(constraint hole_size (min 0.3mm)))

(rule "Acute_Tracks"
\t(constraint track_angle (min 45deg))
\t(condition "A.Type == 'Track'"))

#@kictium disabled
# (rule "SilkToSilk"
#     (constraint silk_clearance (min 0.15mm)))
'''

# Where things are inside the dialog, from its top left corner (a negative number counts from the right or bottom edge)
TREE_X = 80
TREE_ROOT_Y = 60
TREE_ROW_HEIGHT = 23
GRID_FIRST_ROW_Y = 52
GRID_ROW_HEIGHT = 31

SEARCH = ( 130, 25 )
FIRST_SCOPE = ( 500, 453 )

APPLY = ( -245, -24 )
CANCEL = ( -154, -24 )
OK = ( -62, -24 )


def rule_names( text ):
    return [ quoted or bare for quoted, bare in re.findall( r'^\(rule (?:"([^"]+)"|(\S+))', text, re.M ) ]


class Editor:
    """The open dialog: clicks and pictures in the dialog's own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the rules editor' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def row( self, number ):
        return GRID_FIRST_ROW_Y + ( number - 1 ) * GRID_ROW_HEIGHT

    def tree_row( self, number ):
        return TREE_ROOT_Y + ( number - 1 ) * TREE_ROW_HEIGHT

    def picture( self, name ):
        # The pointer rests on blank ground, so no tool tip or hover is in the picture
        self.session.move( *self.point( 900, 285 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def press( self, *keys ):
        self.session.key( *keys, window = self.window )
        self.session.wait_idle( self.geometry )

    def type_text( self, text ):
        names = { '_': 'underscore', ' ': 'space', '.': 'period' }

        self.session.key( *[ names.get( character, character ) for character in text ], window = self.window,
                          refocus = False )

    def edit_cell( self, column_x, row, text ):
        """Select a row, click its cell again to start the in-place editor, replace the text and keep it."""
        self.click( column_x, self.row( row ) )
        self.click( column_x, self.row( row ) )
        self.press( 'ctrl+a' )
        self.type_text( text )
        self.press( 'Return' )


def open_rule( editor, name ):
    """Filter the tree to a rule and select it: the page of the rule appears."""
    editor.click( *SEARCH )
    editor.press( 'ctrl+a' )
    editor.type_text( name )
    editor.session.wait_idle( editor.geometry )
    editor.click( TREE_X + 20, editor.tree_row( 4 ) )


# The page node is the third row of a tree the search has filtered: the root, the group and the page
PAGE_ROW = 3

KEY_NAMES = { ' ': 'space', '/': 'slash', '-': 'minus', '.': 'period' }

# Where the first field of the Board Minimums page is, from the dialog's top left corner
MINIMUM_CLEARANCE = ( 550, 91 )


def open_page( editor, search ):
    """Filter the tree to a page of settings and select it."""
    editor.click( *SEARCH )
    editor.press( 'ctrl+a' )
    editor.session.key( *[ KEY_NAMES.get( c, c ) for c in search ], window = editor.window, refocus = False )
    editor.session.wait_idle( editor.geometry )
    editor.click( TREE_X + 40, editor.tree_row( PAGE_ROW ) )

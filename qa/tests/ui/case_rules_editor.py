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
The rules editor (design section 4.1, piece R3): a fast D then R in the PCB editor opens "PCB Rules and Constraints
Editor" with the unit in its title. The demo is given a rules file with four rules: two clearance rules, a width rule
and a disabled silk rule. The case captures the root table and the tree, a kind's table and a rule's selection, then
edits through the table: a click on a check box disables a rule (gray and italic), a click on a selected name renames it
in place (Esc cancels, Enter keeps), a priority is typed, Duplicate adds a rule next to its source, New Rule makes
`<Kind>_<n>`, and Delete asks first. Apply writes the rules file (checked as text, and that a stock reader would see
the disabled rule as a comment), and the editor opened again shows what was saved.

Piece R4 adds a rule's page (design section 4.1). Its first part runs before the table edits, on the rules as written:
the pages of a clearance rule, a rule with a net class scope, a net class value, a hole clearance rule scoped to an
area, a via style rule, a text rule and a fixed row are captured, the rules that were only looked at must be written
back byte for byte, and one rule is edited on its page: its first scope becomes a net class, its clearance is typed
under the board's minimum, Test Queries counts what it matches, and Apply writes the rule and lowers the minimum (the
board settings hold it once the board is saved).
"""

import json
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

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

# The rules file is the rules as written until something is edited
RULES_ON_DISK = RULES

# Where things are inside the dialog, from its top left corner (a negative number counts from the right or bottom edge)
TREE_X = 80
TREE_ROOT_Y = 60
TREE_ROW_HEIGHT = 23
GRID_FIRST_ROW_Y = 52
GRID_ROW_HEIGHT = 31
NAME_X = 330
PRIORITY_X = 499
ENABLED_X = 563
TYPE_X = 690
NEW_RULE = ( 300, -67 )
DELETE_RULES = ( 417, -67 )
DUPLICATE_RULE = ( 551, -67 )

# With a rule selected in the tree its page appears under the buttons: they are then a fixed distance from the top
PAGE_SHOWN_BUTTONS_Y = 314
SEARCH = ( 130, 25 )
FIRST_SCOPE = ( 500, 453 )
VALUE_WITH_SCOPE_VALUE = ( 519, 684 )
TEST_QUERIES = ( 1249, 363 )
COMMENT = ( 810, 363 )
CLASS_VALUE = ( 388, 570 )

# The editor's properties panel, where a selection is described (screen coordinates)
SELECTION_REGION = ( 1296, 62, 300, 150 )
APPLY = ( -245, -24 )
CANCEL = ( -154, -24 )
OK = ( -62, -24 )


def rule_names( text ):
    return [ quoted or bare for quoted, bare in re.findall( r'^\(rule (?:"([^"]+)"|(\S+))', text, re.M ) ]


def disabled_names( text ):
    return re.findall( r'^#@kictium disabled\n# \(rule "([^"]+)"', text, re.M )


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


# The rules in the file after the page edit (a rule edited on its page is written by the editor, the rest as they were)
RULES_AFTER_PAGES = [ 'Clearance_HV', 'Clearance_Wide', 'Width_Rail', 'Hole_Area', 'Via_Small', 'Acute_Tracks' ]


def open_rule( editor, name ):
    """Filter the tree to a rule and select it: the page of the rule appears."""
    editor.click( *SEARCH )
    editor.press( 'ctrl+a' )
    editor.type_text( name )
    editor.session.wait_idle( editor.geometry )
    editor.click( TREE_X + 20, editor.tree_row( 4 ) )


def rule_pages( session, saved, minimum_clearance, net_class_clearance ):
    """The pages of the kinds, one edit on a page, and what Apply writes."""
    session.key( 'd', 'r' )
    editor = Editor( session )

    # One page for each way a rule is held: a plain rule, a net class scope, the value of a net class, a scope that is an
    # area on a second kind of form, a form with four fields, a rule held as text, and a row with nothing to set
    for name, picture in [ ( 'Clearance_Wide', 'page_rule' ), ( 'Clearance_HV', 'page_net_class' ),
                           ( 'Clearance_POWER', 'page_value' ), ( 'Hole_Area', 'page_area' ),
                           ( 'Via_Small', 'page_via' ), ( 'Acute_Tracks', 'page_text' ),
                           ( 'ShortCircuit', 'page_fixed' ) ]:
        open_rule( editor, name )
        editor.picture( picture )

    # Looking at a page writes nothing: Apply leaves the rules as they were, byte for byte
    editor.click( *APPLY )
    session.wait_idle( editor.geometry )
    session.check( saved() == RULES_ON_DISK, 'Apply wrote rules nobody edited' )

    # The first scope of Clearance_Wide becomes a net class (the default one, which every item has), its clearance
    # goes under the board's minimum of 0.2 mm, and Test Queries counts what it matches
    open_rule( editor, 'Clearance_Wide' )
    editor.click( *FIRST_SCOPE )
    editor.press( 'Down', 'Down', 'Return' )
    editor.picture( 'page_scope_changed' )
    editor.click( *VALUE_WITH_SCOPE_VALUE )
    editor.press( 'ctrl+a' )
    editor.type_text( '0.1' )
    editor.press( 'Tab' )
    editor.click( *COMMENT )
    editor.type_text( 'wider' )
    editor.click( *TEST_QUERIES )
    session.wait_idle( editor.geometry )
    editor.picture( 'page_tested' )
    session.check( minimum_clearance() == 0.2, 'the minimum changed before Apply' )

    editor.click( *APPLY )
    session.wait_idle( editor.geometry )
    editor.picture( 'page_applied' )

    text = saved()

    session.check( re.search( r'\(rule "?Clearance_Wide"?\s+(?:#[^\n]*\s+)?\(constraint clearance \(min 0\.1mm\)\)\s+'
                              r'\(condition "A\.hasNetclass\(\'Default\'\)"\)\s*\)', text ),
                   'the edited rule is not in the file:\n' + text )

    session.check( '# wider' in text, 'the comment is not in the file:\n' + text )

    for block in RULES.split( '\n\n' ):
        name = re.match( r'\(rule "([^"]+)"', block )

        if name and name.group( 1 ) not in ( 'Clearance_Wide', ):
            session.check( block in text, 'the rule %s changed though it was only looked at' % name.group( 1 ) )

    # A net class row is edited on its page too: the value goes to the class, not to the rules file
    open_rule( editor, 'Clearance_POWER' )
    editor.click( *CLASS_VALUE )
    editor.press( 'ctrl+a' )
    editor.type_text( '0.31' )
    editor.press( 'Tab' )
    editor.click( *APPLY )
    session.wait_idle( editor.geometry )
    editor.picture( 'page_value_edited' )
    session.check( saved() == text, 'a net class value was written to the rules file' )

    # OK closes it; the minimum is in the board's settings, which the next save writes
    editor.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )

    # What Test Queries found is selected on the board now that the editor closed with OK
    session.wait_idle( None )
    session.check_picture( 'matches_selected', SELECTION_REGION )
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: minimum_clearance() == 0.1, 15, 'the board save to write the lowered minimum' )
    session.check( net_class_clearance( 'POWER' ) == 0.31, 'the net class is at %r' % net_class_clearance( 'POWER' ) )


CONNECT_RULE = '''
(rule "Connect_GND"
\t(constraint zone_connection thermal_reliefs)
\t(constraint thermal_relief_gap (min 0.5mm))
\t(constraint thermal_spoke_width (opt 0.25mm))
\t(condition "A.NetName == 'GND'"))
'''

# Piece R9: where things are in the dialog, from its top left corner
REPORT_BUTTON = ( 663, 314 )
RULES_TEXT_BUTTON = ( 62, -24 )
CONNECT_GAP = ( 440, 511 )


def connect_report_text( session, editor, saved ):
    """The Polygon Connect Style page, the Report and the Rules Text."""
    editor.click( *CANCEL )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )

    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_dru' ), 'a' ) as handle:
        handle.write( CONNECT_RULE )

    session.key( 'd', 'r' )
    editor = Editor( session )
    open_rule( editor, 'Connect_GND' )
    editor.picture( 'connect_page' )

    # The relief gap is typed on the form, and Apply writes it into the rule with the rest of the rule as it was
    editor.click( *CONNECT_GAP )
    editor.press( 'ctrl+a' )
    editor.type_text( '0.6' )
    editor.press( 'Tab' )
    editor.picture( 'connect_edited' )
    editor.click( *APPLY )
    session.wait_idle( editor.geometry )
    text = saved()
    session.check( 'thermal_relief_gap (min 0.6mm)' in text, 'the gap is not in the file:\n' + text )
    session.check( 'thermal_spoke_width (opt 0.25mm)' in text and "A.NetName == 'GND'" in text,
                   'the rest of the rule changed:\n' + text )

    # Report: the table as text
    editor.click( *REPORT_BUTTON )
    report = harness.wait_for( lambda: session.find_window( r'^Rules Report$' ), 10, 'the report' )
    session.check_picture( 'report', session.window_geometry( report ) )
    session.key( 'Escape', window = report )
    harness.wait_for( lambda: not session.find_window( r'^Rules Report$' ), 10, 'the report to close' )

    # Rules Text: the document as text; text that does not parse is refused with the parser's message
    editor.click( *RULES_TEXT_BUTTON )
    rules_text = harness.wait_for( lambda: session.find_window( r'^Rules Text$' ), 10, 'the rules text' )
    session.check_picture( 'rules_text', session.window_geometry( rules_text ) )
    left, top, width, height = session.window_geometry( rules_text )
    session.click( left + width // 2, top + height // 3 )
    session.key( 'ctrl+End', window = rules_text )
    # A stray word after the last rule: the typed character opens no completion list, which would not hold still
    session.key( 'x', window = rules_text )
    session.click( left + width - 62, top + height - 24 )

    # The text's own caret blinks, so only the lower part of the dialog is waited for and compared: the report and the
    # error the parser gave
    lower = ( left, top + height - 220, width, 220 )

    session.wait_idle( lower )
    session.check_picture( 'rules_text_error', lower )
    session.check( saved() == text, 'the file changed' )
    session.click( left + width - 154, top + height - 24 )
    harness.wait_for( lambda: not session.find_window( r'^Rules Text$' ), 10, 'the rules text to close' )

    editor.click( *CANCEL )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        # The board's minimum clearance is above what the page's rule will ask for
        project_path = os.path.join( directory, 'pic_programmer.kicad_pro' )

        with open( project_path, 'r' ) as handle:
            project = json.load( handle )

        project[ 'board' ][ 'design_settings' ][ 'rules' ][ 'min_clearance' ] = 0.2

        with open( project_path, 'w' ) as handle:
            json.dump( project, handle, indent = 2 )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcb' )

    rules_path = os.path.join( session.project_directory, 'pic_programmer.kicad_dru' )
    project_path = os.path.join( session.project_directory, 'pic_programmer.kicad_pro' )

    def saved():
        with open( rules_path, 'r' ) as handle:
            return handle.read()

    def minimum_clearance():
        with open( project_path, 'r' ) as handle:
            return json.load( handle )[ 'board' ][ 'design_settings' ][ 'rules' ][ 'min_clearance' ]

    def net_class_clearance( name ):
        with open( project_path, 'r' ) as handle:
            classes = json.load( handle )[ 'net_settings' ][ 'classes' ]

        return [ entry[ 'clearance' ] for entry in classes if entry[ 'name' ] == name ][ 0 ]

    rule_pages( session, saved, minimum_clearance, net_class_clearance )

    session.key( 'd', 'r' )
    editor = Editor( session )
    title = session.window_title( editor.window )
    session.check( title in ( 'PCB Rules and Constraints Editor [mm]', 'PCB Rules and Constraints Editor [mil]' ),
                   'the title is %r' % title )

    # The root: every rule of the board in one table, and the tree of categories
    editor.picture( 'root' )

    # Down to the Clearance kind: Electrical opens, and its first kind is Clearance
    editor.click( TREE_X, editor.tree_row( 1 ) )
    editor.press( 'Down', 'Right', 'Down' )
    editor.picture( 'kind' )

    # And to its first rule: the table keeps the kind's rules, the row is selected, the page's place says so
    editor.press( 'Right', 'Down' )
    editor.picture( 'rule' )
    editor.press( 'Up' )

    # Clearance_HV (priority 2) is disabled by its check box: gray and italic
    editor.click( ENABLED_X, editor.row( 2 ) )
    editor.picture( 'disabled' )

    # Esc leaves a name as it was
    editor.click( NAME_X, editor.row( 1 ) )
    editor.click( NAME_X, editor.row( 1 ) )
    editor.press( 'ctrl+a' )
    editor.type_text( 'Abandoned' )
    editor.picture( 'renaming' )
    editor.press( 'Escape' )
    session.check( session.find_window( DIALOG_TITLE ) == editor.window, 'Esc closed the editor' )
    editor.picture( 'rename_cancelled' )

    # Enter keeps a new name
    editor.edit_cell( NAME_X, 1, 'Clearance_Mid' )
    editor.picture( 'renamed' )

    # The priority is typed: Clearance_Mid goes from 1 to 2
    editor.edit_cell( PRIORITY_X, 1, '2' )
    editor.picture( 'priority' )

    # Duplicate puts a copy next to the original; New Rule makes Clearance_1 at priority 1
    editor.click( TYPE_X, editor.row( 2 ) )
    editor.click( *DUPLICATE_RULE )
    editor.picture( 'duplicated' )
    editor.click( NEW_RULE[0], PAGE_SHOWN_BUTTONS_Y )
    editor.picture( 'new' )

    # Delete asks, and the new rule goes
    editor.click( DELETE_RULES[0], PAGE_SHOWN_BUTTONS_Y )
    question = harness.wait_for( lambda: session.find_window( r'^Confirmation$' ), 10, 'the question' )
    session.check_picture( 'question', session.window_geometry( question ) )
    session.key( 'Return', window = question )
    harness.wait_for( lambda: not session.find_window( r'^Confirmation$' ), 10, 'the question to close' )
    editor.picture( 'after_delete' )

    # Nothing is written until Apply
    session.check( rule_names( saved() ) == RULES_AFTER_PAGES,
                   'the file changed before Apply: %r' % rule_names( saved() ) )
    editor.click( *APPLY )

    def applied():
        return 'Clearance_Mid' in saved()

    harness.wait_for( applied, 15, 'Apply to write the rules' )
    text = saved()
    print( text )
    session.check( rule_names( text ) == [ 'Clearance_Mid', 'Clearance_Mid 1', 'Width_Rail', 'Hole_Area', 'Via_Small',
                                           'Acute_Tracks' ],
                   'the saved rules are %r' % rule_names( text ) )
    session.check( disabled_names( text ) == [ 'Clearance_HV', 'SilkToSilk' ],
                   'the disabled rules are %r' % disabled_names( text ) )
    session.check( 'Abandoned' not in text and 'Clearance_1' not in text, 'a cancelled or deleted rule was saved' )

    # OK closes it, and the editor opened again shows what was saved
    editor.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )
    session.check( saved() == text, 'OK changed the saved rules' )

    session.key( 'd', 'r' )
    editor = Editor( session )
    editor.click( TREE_X, editor.tree_row( 1 ) )
    editor.press( 'Down', 'Right', 'Down' )
    editor.picture( 'reloaded' )

    connect_report_text( session, editor, saved )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rules_editor' ) )

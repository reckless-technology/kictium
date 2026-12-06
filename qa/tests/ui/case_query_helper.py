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
The Query Helper (design section 4.4, piece R7). On a demo with a rules file, the first scope of a rule is made a Custom
Query and its Query Helper opens. Captured: the helper as it opens, a function inserted by a double-click, a bad query
checked (the error box), an Altium query converted (and one with no equivalent, which says so and leaves the box
alone), and Cancel, which leaves the scope as it was. OK then keeps a converted query, which Apply writes to the
rules file as a KiCad condition.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_rules_editor import Editor, open_rule, DIALOG_TITLE, FIRST_SCOPE, APPLY, OK

RULES = '''(version 1)

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))
'''

HELPER_TITLE = r'^Query Helper$'
CUSTOM_QUERY_DOWNS = 5

# Where things are inside the helper, from its top left corner
QUERY_BOX = ( 400, 70 )
FIRST_ROW = ( 300, 225 )
CHECK_SYNTAX = ( 254, 535 )
CONVERT = ( 98, 535 )
HELPER_OK = ( -63, -25 )
HELPER_CANCEL = ( -154, -25 )
HELPER_BUTTON = ( 328, 550 )


def window_ids( session ):
    return { w[0] for w in session.mapped_windows() }


class Helper:
    """The open Query Helper: clicks and pictures in its own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( HELPER_TITLE ), 15, 'the Query Helper' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.focus( self.window )
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def picture( self, name ):
        self.session.move( *self.point( 5, 5 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def double_click( self, x, y ):
        self.session.move( *self.point( x, y ) )
        self.session._run( [ 'xdotool', 'click', '--repeat', '2', '--delay', '80', '1' ] )
        self.session.wait_idle( self.geometry )

    def replace_query( self, text ):
        self.click( *QUERY_BOX )
        self.session.key( 'ctrl+a', window = self.window )
        self.type_text( text )

    def type_text( self, text ):
        self.session._run( [ 'xdotool', 'type', '--delay', '40', '--', text ] )
        self.session.wait_idle( self.geometry )

    def convert( self, altium_query, expected_box ):
        """Convert Altium Query...: type the query into its box and press OK. Returns the box that follows, if any."""
        entry = self.click_for_box( *CONVERT, 'conversion' )

        self.session.focus( entry )
        self.type_text( altium_query )
        before = { w[0] for w in self.session.mapped_windows() }
        left, top, width, height = self.session.window_geometry( entry )
        self.session.click( left + width - 68, top + height - 29 )
        harness.wait_for( lambda: entry not in window_ids( self.session ), 10, 'the conversion box to close' )
        self.session.wait_idle( self.geometry )

        if not expected_box:
            return None

        def found():
            return [ w for w in self.session.mapped_windows() if w[0] not in before and w[1] and w[4] > 100 ]

        return harness.wait_for( found, 15, 'the ' + expected_box + ' box' )[-1][0]

    def click_for_box( self, x, y, name ):
        """Click a button that opens a modal box and return the box: the one titled window that was not there."""
        before = { w[0] for w in self.session.mapped_windows() }

        self.click( x, y )

        def found():
            return [ w for w in self.session.mapped_windows() if w[0] not in before and w[1] and w[4] > 100 ]

        return harness.wait_for( found, 15, 'the ' + name + ' box' )[-1][0]


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcbnew' )

    session.key( 'd', 'r' )
    editor = Editor( session )
    open_rule( editor, 'Clearance_Wide' )
    editor.click( *FIRST_SCOPE )
    editor.press( *( [ 'Down' ] * CUSTOM_QUERY_DOWNS ), 'Return' )
    editor.picture( 'scope_custom' )

    editor.click( *HELPER_BUTTON )
    helper = Helper( session )
    helper.picture( 'helper_open' )

    # A double-click on a function writes it at the caret, with the caret between the quotes
    helper.double_click( *FIRST_ROW )
    helper.picture( 'function_inserted' )

    # A query that does not compile is named in a box, and the box has the first error
    helper.replace_query( 'A.Type ==' )
    box = helper.click_for_box( *CHECK_SYNTAX, 'error' )
    session.check_picture( 'error_box', session.window_geometry( box ) )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: box not in window_ids( session ), 10, 'the error box to close' )

    # An Altium query is converted into the box
    helper.convert( 'InNetClass(\'POWER\') And IsVia', None )
    helper.picture( 'converted' )

    # which compiles
    box = helper.click_for_box( *CHECK_SYNTAX, 'result' )
    session.check_picture( 'syntax_ok', session.window_geometry( box ) )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: box not in window_ids( session ), 10, 'the box to close' )

    # A function with no KiCad equivalent is named, and the box keeps what it had
    box = helper.convert( 'IsVia And IsBGA', 'no equivalent' )
    session.check_picture( 'no_equivalent', session.window_geometry( box ) )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: box not in window_ids( session ), 10, 'the box to close' )
    helper.picture( 'after_no_equivalent' )

    # OK refuses a query that does not compile
    helper.replace_query( 'A.Type ==' )
    box = helper.click_for_box( *HELPER_OK, 'refusal' )
    session.key( 'Return', window = box )
    harness.wait_for( lambda: box not in window_ids( session ), 10, 'the box to close' )
    session.check( helper.window in window_ids( session ), 'OK closed the helper on a query that does not compile' )

    # Cancel leaves the scope as it was: a Custom Query with nothing in it
    helper.click( *HELPER_CANCEL )
    harness.wait_for( lambda: helper.window not in window_ids( session ), 10, 'the helper to close' )
    editor.picture( 'cancelled' )

    # OK keeps the converted query in the scope, and Apply writes it as a KiCad condition
    editor.click( *HELPER_BUTTON )
    helper = Helper( session )
    helper.convert( 'InNetClass(\'POWER\') And IsVia', None )
    helper.click( *HELPER_OK )
    harness.wait_for( lambda: helper.window not in window_ids( session ), 10, 'the helper to close' )
    editor.picture( 'kept' )
    editor.click( *APPLY )
    session.wait_idle( editor.geometry )

    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_dru' ), 'r' ) as handle:
        text = handle.read()

    session.check( re.search( r"\(condition \"\(?A\.hasNetclass\('POWER'\) && A\.Type == 'Via'\)?\"\)", text ),
                   'the converted query is not in the rules file:\n' + text )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'query_helper' ) )

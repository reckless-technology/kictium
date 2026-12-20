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
The rules editor's Priorities dialog (design section 4.2, piece R5): the Priorities... button of the rules editor opens
"Edit Rule Priorities" on the selected kind, showing its rules in the order the engine reads them. The demo is given a
rules file with two clearance rules. Decrease Priority moves the first (Clearance_Wide, last in the file) down one
place, captured before and after; Increase Priority puts it back; Close returns to the editor, and Apply writes the
rules file with the changed order.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import rules_editor as editor_case

PRIORITIES_TITLE = r'^Edit Rule Priorities$'

RULES = '''(version 1)

(rule "Clearance_HV"
\t(constraint clearance (min 0.5mm))
\t(condition "A.hasNetclass('HV')"))

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))
'''

PRIORITIES_BUTTON = ( 300, -25 )
ROW_X = 400
FIRST_ROW_Y = 80
INCREASE = ( 80, -24 )
DECREASE = ( 200, -24 )
CLOSE = ( -50, -24 )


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

    # Down to the Clearance kind, then open Priorities
    editor.click( editor_case.TREE_X, editor.tree_row( 1 ) )
    editor.press( 'Down', 'Right', 'Down' )
    editor.click( *PRIORITIES_BUTTON )

    window = harness.wait_for( lambda: session.search_windows( PRIORITIES_TITLE ), 15, 'the priorities dialog' )[0]
    session.wait_idle( None )
    dialog = editor_case.Editor.__new__( editor_case.Editor )
    dialog.session = session
    dialog.window = window
    dialog.geometry = session.window_geometry( window )
    dialog.picture( 'opened' )

    # The first rule (priority 1) goes down one place
    dialog.click( ROW_X, FIRST_ROW_Y )
    dialog.picture( 'selected' )
    dialog.click( *DECREASE )
    dialog.picture( 'decreased' )

    # And back
    dialog.click( *INCREASE )
    dialog.picture( 'increased' )
    dialog.click( *DECREASE )

    dialog.click( *CLOSE )
    harness.wait_for( lambda: not session.search_windows( PRIORITIES_TITLE ), 10, 'the dialog to close' )

    # Nothing is written until Apply
    session.check( editor_case.rule_names( saved() ) == [ 'Clearance_HV', 'Clearance_Wide' ],
                   'the file changed before Apply' )
    editor.click( *editor_case.APPLY )
    harness.wait_for( lambda: editor_case.rule_names( saved() )[0] == 'Clearance_Wide', 15, 'Apply to write the rules' )
    session.check( editor_case.rule_names( saved() ) == [ 'Clearance_Wide', 'Clearance_HV' ],
                   'the saved rules are %r' % editor_case.rule_names( saved() ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rules_priorities' ) )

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
A design rule check that stops before it starts keeps the board's exclusions (#1006).

The Plot dialog's Run DRC... opens the older checker. With a rules file that does not parse it checks nothing, and the
violations on the board must stay: closing the editor records the exclusions of the violations on the board and writes
the project file, with no save asked for. (A plain save does not record them, so it proves nothing here.)

The project is opened with one exclusion in it, and the rules file is broken once the board is open, so that only the
run reads it. Then Plot, Run DRC..., Run DRC, both dialogs closed, and the editor closed: the project file must still
hold the exclusion. That a saved exclusion is loaded again is what ui_exclude_violation checks.
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.drc_exclusion import OBJECT_IDS, add_exclusion, project_file

PLOT_TITLE = r'^Plot$'
CHECKER_TITLE = r'^Design Rules Checker$'

# The Plot dialog's Run DRC... button, from the dialog's left and bottom edges
PLOT_RUN_DRC = ( 60, -25 )

# Not a rules file at all, so that no reader of single bad rules can pass over it
BROKEN_RULES = '(version 1)\n(rule broken\n'


def open_dialog( session, title ):
    """Wait for a dialog to open and settle, and return its window."""
    window = harness.wait_for( lambda: session.search_windows( title ), 15, 'the window %s' % title )[0]
    session.wait_idle( None )
    return window


def close_dialog( session, title ):
    session.key( 'Escape', window = open_dialog( session, title ) )
    harness.wait_for( lambda: not session.search_windows( title ), 15, 'the window %s to close' % title )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_exclusion():
        directory = original_copy()
        add_exclusion( directory )
        return directory

    session.copy_demo = copy_with_exclusion
    session.start_editor( 'pcb' )

    with open( project_file( session.project_directory, 'kicad_dru' ), 'w', encoding = 'utf-8' ) as rules:
        rules.write( BROKEN_RULES )

    session.key( 'f', 'l' )
    left, top, _width, height = session.window_geometry( open_dialog( session, PLOT_TITLE ) )
    session.click( left + PLOT_RUN_DRC[0], top + height + PLOT_RUN_DRC[1] )

    checker = open_dialog( session, CHECKER_TITLE )
    checker_region = session.window_geometry( checker )
    before = session.capture( 'checker', checker_region )

    # Run DRC is the default button; the run says that the rules could not be compiled, and nothing is checked
    session.key( 'Return', window = checker )
    session.wait_for_change( checker_region, before )
    session.wait_idle( checker_region )
    session.check_picture( 'not_run', checker_region )

    close_dialog( session, CHECKER_TITLE )
    close_dialog( session, PLOT_TITLE )

    # Nothing was edited, so the editor closes without asking anything, and writes the project file on its way out
    session.check( not session.window_title().startswith( '*' ), 'the refused check marked the board as changed' )
    session.close_window( session.window_id )
    harness.wait_for( lambda: session.editor.poll() is not None, 60, 'the editor to close' )

    with open( project_file( session.project_directory, 'kicad_pro' ), encoding = 'utf-8' ) as handle:
        exclusions = json.load( handle )['board']['design_settings']['drc_exclusions']

    objects = [ [ item['value'] for item in exclusion['marker']['items'] ] for exclusion in exclusions ]
    session.check( objects == [ OBJECT_IDS ], 'the closed project has the exclusions %r' % ( objects, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drc_run_exclusions' ) )

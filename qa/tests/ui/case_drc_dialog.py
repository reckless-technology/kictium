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
The Design Rule Checker (design section 5.1, piece C6): a fast T then D in the PCB editor opens "Design Rule Checker"
with the unit in its title. Captured: Report Options, and the Electrical page of Rules To Check, a row for each kind of
rule with Online, Batch and Severity (Online is a dash for a kind that cannot run on-line yet, and ticked for every one
that can). The Batch box of Un-Routed Net is unticked and the Online box of Clearance unticked; OK keeps them, and after
a save the project holds them (the severity of unconnected items as ignore, `rule_online.Clearance` as false) and the
dialog opened again shows them.

Run Design Rule Check... closes the dialog and runs the batch against a 100 mil clearance rule around one resistor, and
the Messages panel opens on the violations (captured). T then M deletes the violations and the panel is empty (captured);
C then C runs the check again without a dialog and shows the same rows.

The other cases that need a checked board (`ui_messages_panel`, `ui_drc_overlay`) run it through #run_check.
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.drc_dialog import Checker, DIALOG_TITLE, RUN_CHECK, write_rules


# Where things are inside the dialog, from its top left corner (a negative number counts from the right or bottom edge)
TREE_REPORT_OPTIONS = ( 89, 22 )
TREE_ELECTRICAL = ( 85, 68 )
ONLINE_X = 667
BATCH_X = 737
OK = ( -63, -25 )
CANCEL = ( -154, -25 )
CLEARANCE_ROW = 1
UNROUTED_NET_ROW = 3


def project_settings( session ):
    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_pro' ), 'r' ) as handle:
        return json.load( handle )['board']['design_settings']


def case( session, arguments ):
    session.start_editor( 'pcb' )
    write_rules( session )

    session.key( 't', 'd' )
    checker = Checker( session )
    checker.picture( 'report_options' )

    checker.click( *TREE_ELECTRICAL )
    checker.picture( 'electrical' )

    # Un-Routed Net is not checked any more, and Clearance is taken off the on-line check (every kind that can run
    # on-line is on until it is turned off)
    checker.click( BATCH_X, checker.row_y( UNROUTED_NET_ROW ) )
    checker.click( ONLINE_X, checker.row_y( CLEARANCE_ROW ) )
    checker.picture( 'edited' )
    checker.click( *OK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the checker to close' )

    # The settings are in the project once the board is saved
    session.wait_title( r'^\*', 10 )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )
    settings = project_settings( session )
    session.check( settings['rule_severities']['unconnected_items'] == 'ignore',
                   'unconnected items are %r in the project' % settings['rule_severities']['unconnected_items'] )
    session.check( settings['rule_severities']['clearance'] == 'error', 'clearance is no longer an error' )
    session.check( settings.get( 'rule_online', {} ).get( 'Clearance' ) is False,
                   'the project holds %r for the on-line flags' % settings.get( 'rule_online' ) )

    # The dialog shows what was kept
    session.key( 't', 'd' )
    checker = Checker( session )
    checker.click( *TREE_ELECTRICAL )
    checker.picture( 'kept' )

    # Run: the dialog goes and the Messages panel shows the violations
    checker.click( *RUN_CHECK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 20, 'the checker to close' )
    session.wait_idle( None, timeout = 240, interval = 1.0, equal_captures = 5 )

    messages = session.region( 'pcb_messages' )
    time_column = [ ( 945, 0, 40, 300 ) ]
    session.check_picture( 'messages', messages, masks = time_column )
    first = session.capture( 'first_run', messages )

    # T M deletes the violations
    session.key( 't', 'm' )
    session.wait_for_change( messages, first )
    session.wait_idle( messages )
    session.check_picture( 'reset', messages, masks = time_column )
    emptied = session.capture( 'emptied', messages )

    # C C runs the check with no dialog and finds the same as the first run
    session.key( 'c', 'c' )
    session.wait_for_change( messages, emptied )
    session.wait_idle( None, timeout = 240, interval = 1.0, equal_captures = 5 )
    session.check( not session.search_windows( DIALOG_TITLE ), 'C C opened the checker' )
    second = session.capture( 'compiled', messages )
    session.check( not session.pictures_differ( first, second, masks = time_column ),
                   'the check from C C found something else' )

if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drc_dialog' ) )

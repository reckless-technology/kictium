#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
Board Information (R B), issue 302: the Board Report checklist with every item off and Report unavailable, All On,
Report producing the report in a box of its own, the last four items (rule violations, net lengths, hole to hole
distances, stackup thicknesses) ticked alone, in two reports, and "Selected objects only" with R10 selected reporting
on that part alone. The dialogs are driven by keys (Tab and Space), so the case does not depend on where the buttons sit.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

CHECKLIST_TITLE = r'^Board Report$'
REPORT_TITLE = r'^Board Information Report'

# a pad of R10
R10_PAD = ( 296, 257 )
EMPTY_CANVAS = ( 900, 850 )


def open_checklist( session ):
    session.key( 'r', 'b' )
    dialog = session.wait_for_window( CHECKLIST_TITLE )
    session.wait_idle()
    return dialog


def press( session, dialog, *keys ):
    session.key( *keys, window = dialog )
    session.wait_idle()


def show_report( session, checklist, name ):
    """Press Report (the checklist's focus is on the box next to it) and capture the report box."""
    press( session, checklist, 'space' )
    report = session.wait_for_window( REPORT_TITLE )
    session.wait_idle()
    session.check_picture( name, session.window_geometry( report ) )
    session.key( 'Escape', window = report )
    harness.wait_for( lambda: not session.search_windows( REPORT_TITLE ), 10, 'the report to close' )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )

    # Every item is off to begin with, and Report cannot be pressed
    checklist = open_checklist( session )
    session.check_picture( 'all_off', session.window_geometry( checklist ) )

    # All On ticks them all, and Report is there
    press( session, checklist, 'Tab', 'space' )
    session.check_picture( 'all_on', session.window_geometry( checklist ) )

    # All Off clears them again, All On ticks them once more
    press( session, checklist, 'Tab', 'space' )
    session.check_picture( 'all_off_again', session.window_geometry( checklist ) )
    press( session, checklist, 'shift+Tab', 'space' )

    # Report shows the whole board's report: from All On, Tab past All Off and the box to Report
    press( session, checklist, 'Tab', 'Tab', 'Tab' )
    show_report( session, checklist, 'report_board' )
    press( session, checklist, 'Escape' )
    harness.wait_for( lambda: not session.search_windows( CHECKLIST_TITLE ), 10, 'the checklist to close' )

    # The items added last. The list's focus starts on its first row, so seven Downs reach the eighth, Rule Violations;
    # the box that follows is Net Lengths, which has a long report of its own and is ticked alone afterwards
    checklist = open_checklist( session )
    press( session, checklist, *( [ 'Down' ] * 7 ), 'space' )       # Rule Violations
    press( session, checklist, 'Down', 'Down', 'space' )            # Hole to Hole Distances
    press( session, checklist, 'Down', 'space' )                    # Stackup Thicknesses
    session.check_picture( 'rules_holes_stackup', session.window_geometry( checklist ) )
    press( session, checklist, 'Tab', 'Tab', 'Tab', 'Tab' )         # All On, All Off, the box, Report
    show_report( session, checklist, 'report_rules_holes_stackup' )
    press( session, checklist, 'Escape' )
    harness.wait_for( lambda: not session.search_windows( CHECKLIST_TITLE ), 10, 'the checklist to close' )

    checklist = open_checklist( session )
    press( session, checklist, *( [ 'Down' ] * 8 ), 'space' )       # Net Lengths
    press( session, checklist, 'Tab', 'Tab', 'Tab', 'Tab' )
    show_report( session, checklist, 'report_net_lengths' )
    press( session, checklist, 'Escape' )
    harness.wait_for( lambda: not session.search_windows( CHECKLIST_TITLE ), 10, 'the checklist to close' )

    # With R10 selected, "Selected objects only" reports on that part alone
    session.click( *R10_PAD )
    session.move( *EMPTY_CANVAS )
    checklist = open_checklist( session )
    press( session, checklist, 'Tab', 'space' )          # All On
    press( session, checklist, 'Tab', 'Tab', 'space' )   # the box: Selected objects only
    session.check_picture( 'selected_only', session.window_geometry( checklist ) )
    press( session, checklist, 'Tab' )                   # Report
    show_report( session, checklist, 'report_selected' )
    press( session, checklist, 'Escape' )
    harness.wait_for( lambda: not session.search_windows( CHECKLIST_TITLE ), 10, 'the checklist to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_report' ) )

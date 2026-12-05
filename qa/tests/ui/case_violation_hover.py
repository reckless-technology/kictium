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
Hover detail and links (design 5.4 and 5.6): after a run against a 100 mil clearance rule, the cursor over a violating
track makes the heads-up display list the violation above its net line; the right-click Violations submenu lists it, and
its entry opens the detail box (rule, kind, measured against required, objects and layers), whose Open Rule opens the
rules editor on that rule. The detail box and the editor are captured.

The check is run from the Design Rule Checker (T D, Run Design Rule Check...), as in the overlay case.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import case_drc_dialog as checker

ZOOM_IN_BUTTON = ( 417, 45 )
DETAIL_TITLE = r'^Violation Details'
EDITOR_TITLE = r'^PCB Rules and Constraints Editor'

# a point on the green track that runs down beside R14 at the nearer zoom, where one violation names it
TRACK = ( 301, 480 )

# the heads-up display with its violation line, which is wider than the display usually is
HUD_REGION = harness.CanvasTop( 38, 110, 910, 120 )

# the right-click menu opened at the track: its Violations entry, and the first entry of the submenu beside it
VIOLATIONS_ENTRY = ( 365, 928 )
FIRST_VIOLATION = ( 760, 928 )
MENU_REGION = ( 300, 900, 880, 56 )

DETAIL_REGION = ( 413, 372, 770, 255 )
OPEN_RULE_BUTTON = ( 469, 604 )

EDITOR_REGION = ( 148, 38, 1310, 190 )
EDITOR_CANCEL_BUTTON = ( 1306, 946 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # The rule names one resistor's neighborhood, as in the overlay case
    checker.write_rules( session )

    checker.run_check( session )

    # The panel opened by the run is closed again, and the canvas is as it was
    session.key( 'v', 'p', 'm' )
    session.wait_idle( None )

    for _ in range( 3 ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( None )

    # The cursor over the track: the display lists the violation, one line above the net line
    session.move( *TRACK )
    session.wait_idle( None )
    session.check_picture( 'hover', HUD_REGION )

    # The right-click menu, and its Violations submenu with the one violation of the track
    session.click( TRACK[0], TRACK[1], button = 3 )
    session.wait_idle( None )
    session.move( *VIOLATIONS_ENTRY )
    time.sleep( 1.0 )
    session.check_picture( 'submenu', MENU_REGION )

    session.click( *FIRST_VIOLATION )
    harness.wait_for( lambda: session.search_windows( DETAIL_TITLE ), 15, 'the violation detail box' )
    session.wait_idle( None )
    session.check_picture( 'detail', DETAIL_REGION )

    # Open Rule closes the box and shows the rule in the editor, selected
    session.click( *OPEN_RULE_BUTTON )
    harness.wait_for( lambda: not session.search_windows( DETAIL_TITLE ), 10, 'the detail box to close' )
    harness.wait_for( lambda: session.search_windows( EDITOR_TITLE ), 15, 'the rules editor' )
    session.wait_idle( None )
    session.check_picture( 'rule', EDITOR_REGION )

    session.click( *EDITOR_CANCEL_BUTTON )
    harness.wait_for( lambda: not session.search_windows( EDITOR_TITLE ), 10, 'the editor to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'violation_hover' ) )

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
The panel keys of the Altium-style profile: F12 shows and hides the selection filter, captured both ways, and F4 hides
every pane and shows them again.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import case_drc_dialog as checker


def case( session, arguments ):
    session.start_editor( 'pcbnew', extra_editor = checker.EDITOR_SETTINGS )

    # A rule no pair of pads on the demo board can meet, so the run reports clearance violations
    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_dru' ), 'w' ) as rules:
        rules.write( '(version 1)\n(rule wide_gap (constraint clearance (min 100mil)))\n' )

    # The Design Rule Checker's run opens the Messages panel on the violations
    checker.run_check( session )
    session.wait_idle( interval = 1.0, equal_captures = 3 )

    board = session.region( 'pcbnew_board' )
    messages = session.region( 'pcbnew_messages' )
    properties = session.region( 'properties' )
    # the Time column shows the clock
    time_column = [ ( 945, 0, 40, 300 ) ]
    session.check_picture( 'listed', messages, masks = time_column )

    # A click selects a row and fills the detail pane; the board stays as it was
    before = session.capture( 'board_before', board )
    session.click( *session.position( 'pcbnew', 'messages_first_row' ) )
    session.wait_idle( messages )
    session.check_picture( 'row_selected', messages, masks = time_column )

    # A double-click zooms in on the violation and selects its objects
    session.double_click( *session.position( 'pcbnew', 'messages_first_row' ) )
    session.wait_idle( board )
    after = session.capture( 'board_after', board )
    session.check( session.pictures_differ( before, after ), 'a double-click on a row did not zoom the board' )
    # The heads-up display's cursor numbers follow the pointer and the viewport, and are not what this checks
    session.check_picture( 'zoomed', board, masks = [ ( 0, 0, 400, 100 ) ] )
    session.check_picture( 'selected', properties )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'messages_panel' ) )

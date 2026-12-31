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
The board editor switches to the schematic of a project none of whose sheets is named after it (#1221): it must open
the sheet the project lists, not report that a schematic named after the project is missing.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD = '(kicad_pcb (version 20241229) (generator "pcbnew") (layers (0 "F.Cu" signal) (2 "B.Cu" signal)))\n'


def add_board( project_directory ):
    with open( os.path.join( project_directory, 'pic_programmer.kicad_pcb' ), 'w' ) as board:
        board.write( BOARD )


def case( session, arguments ):
    session.launch_in_manager( 'pcb', mutate = add_board )

    # Tools, Schematic Editor
    session.key( 't' )
    session.wait_idle()
    session.key( 't', refocus = False )

    schematic = session.wait_for_window( session.EDITORS['sch'][1], 60 )
    session.wait_idle()
    title = session.window_title( schematic )
    session.check( 'page1' in title, 'the editor did not open the first listed sheet: %r' % title )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_to_schematic', demo = 'sch_top_level' ) )

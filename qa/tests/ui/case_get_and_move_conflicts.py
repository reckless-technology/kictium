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
A footprint fetched with Get and Move Footprint shows the courtyard conflicts it is carried into, as one picked up
where it lies does.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# empty canvas below the board, and the item of the menu opened there which fetches a footprint by its reference
EMPTY_CANVAS_POINT = ( 500, 860 )
GET_AND_MOVE_ITEM = ( 606, 175 )
# the column of resistors at the board's lower left, and where R2's first pad is put to lay R2 over R3
COLUMN_REGION = ( 110, 590, 190, 140 )
ONTO_R3 = ( 137, 622 )
# the shading of a courtyard conflict over the pour
CONFLICT_COLOR = ( 213, 115, 154 )


def conflict_marks( session ):
    return session.horizontal_runs( COLUMN_REGION, CONFLICT_COLOR, 8 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.check( not conflict_marks( session ), 'a courtyard conflict is shaded before anything moves' )

    session.move( *EMPTY_CANVAS_POINT )
    session.open_menu( *EMPTY_CANVAS_POINT, button = 3 )
    session.wait_idle()
    session.click( *GET_AND_MOVE_ITEM )
    session.wait_idle()
    session.key( 'r', '2', 'Return', refocus = False )
    session.wait_idle()
    session.carry( EMPTY_CANVAS_POINT, ONTO_R3 )
    harness.wait_for( lambda: conflict_marks( session ), 30, 'the conflict with R3 to be shaded' )

    session.key( 'Escape' )
    harness.wait_for( lambda: not conflict_marks( session ), 30, 'the shading to go with the move' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'get_and_move_conflicts' ) )

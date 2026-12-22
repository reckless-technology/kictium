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
A text with no number in it, typed into a length row of the Properties panel, is refused (#880, for #879): the info bar
says "Invalid length." (captured), and the row and the setting keep their value.

The row is Grid origin X, with nothing selected. It is given a length first, because a typo once set a length to 0,
which the board's grid origin already is. The setting is read from the saved board, and after the typo the title must
not be marked modified. A second length then changes the row again.

The rows' places in the panel are worked out from the picture of ui_document_properties_pcb.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.property_rows import INFOBAR_REGION, capture_rows, click_row, is_infobar_shown, saved_values
from ui_common.property_rows import type_value, wait_for_infobar

# Relative to the panel's top left. The Selection Filter group's arrow, and once it is closed, the Grid group's heading,
# the value of Grid origin X, and the group's rows
SELECTION_FILTER_ARROW = ( 249, 58 )
GRID_HEADING = ( 300, 552 )
GRID_ORIGIN_X = ( 460, 630 )
GRID_ROWS = ( 244, 540, 280, 130 )

SAVED_ORIGIN = r'\(grid_origin ([-\d.]+) ([-\d.]+)\)'


def case( session, arguments ):
    session.start_editor( 'pcb' )
    click_row( session, SELECTION_FILTER_ARROW )

    # A length is set
    unset = capture_rows( session, 'unset', GRID_HEADING, GRID_ROWS )
    type_value( session, GRID_ORIGIN_X, '1', '2', 'period', '5' )
    saved = saved_values( session, SAVED_ORIGIN )
    session.check( saved == [ ( '12.5', '0' ) ], '12.5 was saved as the grid origin %r' % ( saved, ) )
    valid = capture_rows( session, 'valid', GRID_HEADING, GRID_ROWS )
    session.check( session.pictures_differ( unset, valid ), 'the row does not show the length typed' )

    # A typo is refused
    session.check( not is_infobar_shown( session ), 'an info bar is up before the typo' )
    type_value( session, GRID_ORIGIN_X, 'a', 'b', 'c' )
    wait_for_infobar( session, True )
    session.check_picture( 'invalid_length', INFOBAR_REGION )
    refused = capture_rows( session, 'refused', GRID_HEADING, GRID_ROWS )
    session.check( not session.pictures_differ( valid, refused ), 'the row changed at the typo' )
    session.check( '*' not in session.window_title(), 'the typo modified the board' )
    wait_for_infobar( session, False )

    # Another length is set
    type_value( session, GRID_ORIGIN_X, '2', '0' )
    saved = saved_values( session, SAVED_ORIGIN )
    session.check( saved == [ ( '20', '0' ) ], '20 was saved as the grid origin %r' % ( saved, ) )
    session.check( not is_infobar_shown( session ), 'a valid length brought up an info bar' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'properties_invalid_length' ) )

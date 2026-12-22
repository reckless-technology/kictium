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
A text with no number in it, typed into the Island Area of a paused polygon pour (P G, then Tab), is refused (#880, for
#883): the info bar says "Invalid area." (captured), and the area stays as it was.

The panel fills its rows from the pour's settings again after every edit, so the row shows the setting. It is given an
area first, so that neither the default nor 0 can pass for a kept value. A last area is typed, the pour is placed, and
its zone in the saved board must have that area. The area is saved only when Remove Islands Less Than is ticked and
Remove Dead Copper is not, so the case unticks the second, which is on by default.

The rows' places in the panel are those of the picture of ui_polygon_pour_fill_fields.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.pour_placement import CORNERS
from ui_common.property_rows import INFOBAR_REGION, capture_rows, click_row, is_infobar_shown, saved_values
from ui_common.property_rows import type_value, wait_for_infobar

# Relative to the panel's top left: the group's heading, the ticks of Remove Dead Copper and Remove Islands Less Than,
# the value of Island Area, and the rows of the last two
POUR_HEADING = ( 330, 58 )
REMOVE_DEAD_COPPER = ( 449, 344 )
REMOVE_ISLANDS = ( 449, 188 )
ISLAND_AREA = ( 490, 214 )
ISLAND_ROWS = ( 244, 175, 296, 52 )

SAVED_AREA = r'\(island_area_min ([\d.]+)\)'


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.key( 'p', 'g' )
    session.wait_input_handled()
    session.key( 'Tab' )
    session.wait_idle( session.region( 'properties_panel_full' ) )

    # An area is set
    click_row( session, REMOVE_DEAD_COPPER )
    click_row( session, REMOVE_ISLANDS )
    unset = capture_rows( session, 'unset', POUR_HEADING, ISLAND_ROWS )
    type_value( session, ISLAND_AREA, '5' )
    valid = capture_rows( session, 'valid', POUR_HEADING, ISLAND_ROWS )
    session.check( session.pictures_differ( unset, valid ), 'the row does not show the area typed' )

    # A typo is refused
    session.check( not is_infobar_shown( session ), 'an info bar is up before the typo' )
    type_value( session, ISLAND_AREA, 'a', 'b', 'c' )
    wait_for_infobar( session, True )
    session.check_picture( 'invalid_area', INFOBAR_REGION )
    refused = capture_rows( session, 'refused', POUR_HEADING, ISLAND_ROWS )
    session.check( not session.pictures_differ( valid, refused ), 'the row changed at the typo' )
    wait_for_infobar( session, False )

    # Another area is set
    type_value( session, ISLAND_AREA, '2' )
    session.check( session.pictures_differ( valid, capture_rows( session, 'last', POUR_HEADING, ISLAND_ROWS ) ),
                   'the row does not show the last area typed' )
    session.check( not is_infobar_shown( session ), 'a valid area brought up an info bar' )

    # Esc resumes. The corners and a right-click place the pour, and a second right-click ends the placement
    session.key( 'Escape' )
    session.wait_input_handled()

    for corner in CORNERS:
        session.click( *corner )

    session.click( *CORNERS[2], button = 3 )
    session.wait_idle()
    session.click( *CORNERS[0], button = 3 )
    session.wait_idle()

    saved = saved_values( session, SAVED_AREA )
    session.check( saved == [ '2' ], 'the pour was saved with the island areas %r' % ( saved, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_invalid_area' ) )

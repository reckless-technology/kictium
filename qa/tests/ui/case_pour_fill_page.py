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
The pour properties' Fill page (#298): on a board with one pour, GND Top, saved as None (outline only), the Polygon
Manager opens with it selected and its properties beside the list. The case reaches the page and its controls by
keyboard from one click on the notebook's first tab, found by its underline wherever the pour list's width puts it:
Ctrl+PgDn twice to the Fill tab, then Tab down the page, which runs in reading order. The pictures hold the pour
properties' side alone, from the notebook's left to the manager's right, so the list's width does not change them. Its
pictures: the page with None (every hatch row greyed with its value, Hatch mode under Fill mode, Track width last with
the hatch width, no gap between rows, and the pour-over row under the island options); Hatched, the same rows enabled
and Track width gone; 45 Degree, which sets the orientation to 45; and an orientation of 30, which leaves Hatch mode
blank. Cancelling the manager leaves the board unwritten. The mode and orientation table is the unit test
PolygonPours/TheHatchModeReadsBackAsAltiumShowsIt.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
BOARD_FILE = 'pour_fill.kicad_pcb'

# The one click: the notebook's first tab, Clearances & Pad Connections, which the notebook shows as the manager opens.
# A notebook underlines its selected tab in the theme's accent across the tab's width; nothing else in the manager's
# upper part draws that color as long (a ticked check box is under 20 pixels), so the first such line found is that
# tab's, wherever the pour list's width puts the notebook. The tab row sits under Zone name, Net name and Locked, well
# inside the top TAB_SEARCH_HEIGHT rows.
ACCENT = ( 224, 160, 56 )
TAB_UNDERLINE_LENGTH = 100
TAB_SEARCH_HEIGHT = 300

# The pictures start this far left of the first tab's underline: the notebook's frame and the labels above it, and none
# of the pour list
PICTURE_MARGIN = 12


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = BOARD_FILE )

    board_path = os.path.join( session.project_directory, BOARD_FILE )

    with open( board_path, 'rb' ) as handle:
        board_before = handle.read()

    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    window = session.window_geometry( dialog )

    underlines = session.horizontal_runs( ( window[ 0 ], window[ 1 ], window[ 2 ], TAB_SEARCH_HEIGHT ), ACCENT,
                                          TAB_UNDERLINE_LENGTH )
    session.check( underlines, 'no selected tab underlined in the Polygon Manager' )
    tab_x, tab_y, tab_length = underlines[ 0 ]
    first_tab = ( tab_x + tab_length // 2, tab_y - 15 )
    properties_left = tab_x - PICTURE_MARGIN
    properties_side = ( properties_left, window[ 1 ], window[ 0 ] + window[ 2 ] - properties_left, window[ 3 ] )

    def press( *keys ):
        session.key( *keys, window = dialog )
        session.wait_idle( window )

    def choose( steps_down ):
        """Open the focused choice with space and pick its item steps_down from the top (Home, then Down)."""
        press( 'space' )
        press( 'Home', *( [ 'Down' ] * steps_down ), 'Return' )

    def picture( name ):
        # The pointer rests above the dialog, so no tool tip or hover is in the picture
        session.move( window[ 0 ] + 300, max( 0, window[ 1 ] - 20 ) )
        session.wait_idle( window )
        session.check_picture( name, properties_side )

    # The Fill tab, third: the first tab takes the focus, and Ctrl+PgDn moves along the tabs
    session.click( *first_tab )
    session.wait_idle( window )
    press( 'ctrl+Next', 'ctrl+Next' )
    picture( 'fill_none' )

    # Tab into the page: Fill mode, first. Hatched is its second item
    press( 'Tab' )
    choose( 1 )
    picture( 'fill_hatched' )

    # Hatch mode, next: 45 Degree, its second item, sets the orientation to 45
    press( 'Tab' )
    choose( 1 )
    picture( 'hatch_45' )

    # Orientation, next: Tab selects its text, and 30 degrees is no mode of Altium's, so Hatch mode goes blank
    press( 'Tab' )
    press( 'ctrl+a', '3', '0' )
    picture( 'hatch_custom' )

    # Off the edited field to Hatch width, then cancel the manager: the board file has not been written
    press( 'Tab' )
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close' )

    with open( board_path, 'rb' ) as handle:
        session.check( handle.read() == board_before, 'cancelling changed ' + BOARD_FILE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_fill_page', demo = 'pour_fill' ) )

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
blank. The mode and orientation table is the unit test PolygonPours/TheHatchModeReadsBackAsAltiumShowsIt.

Cancel undoes the whole change, a deliberate difference from Altium, which marks the pour modified at once and leaves
the change for Undo (decided on #298). After the case cancels the manager, the board file is unwritten, and in memory
the pour is as it was: the editor's Undo and Redo buttons look as they did before the manager opened (both greyed,
since nothing has been done), the Polygon Manager opened again shows the Fill page with the same picture as the first
(fill_none: None, not Hatched, and the hatch fields as they were), and the pour's Modified box in the list is not
ticked. A ticked box is read from its fill in the theme's accent, which the case first finds on the ticked Name filter
box beside the list, so an unticked reading means that box is drawn unticked, not that the color is missing.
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

# The Fill tab's underline is shorter than the first tab's, and still longer than a ticked box (under 20 pixels)
SHORT_TAB_UNDERLINE_LENGTH = 40

# The pictures start this far left of the first tab's underline: the notebook's frame and the labels above it, and none
# of the pour list
PICTURE_MARGIN = 12

# The editor's Undo and Redo buttons, left of the main toolbar's center; greyed when there is nothing to undo or redo,
# and a different picture when there is. Screen coordinates, as the other cases' toolbar regions.
UNDO_REDO_REGION = ( 255, 30, 70, 32 )

# Regions of the Polygon Manager as offsets from its window's top left: the list row of the one pour, across the
# Modified column (a ticked box is drawn in the accent), and the Name filter box beside the list, which is ticked
MODIFIED_CELL = ( 382, 128, 76, 26 )
TICKED_NAME_FILTER_BOX = ( 644, 8, 26, 28 )
CHECK_BOX_FILL_LENGTH = 8

# The outline preview at the picture's bottom left, in the picture's own coordinates
OUTLINE_PREVIEW = ( 0, 694, 236, 250 )


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = BOARD_FILE )

    board_path = os.path.join( session.project_directory, BOARD_FILE )

    with open( board_path, 'rb' ) as handle:
        board_before = handle.read()

    # Nothing done yet: Undo and Redo are greyed, the picture every later one is compared with
    undo_redo_before = session.capture( 'undo_redo_before', UNDO_REDO_REGION )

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

    def picture( name, masks = () ):
        # The pointer rests above the dialog, so no tool tip or hover is in the picture
        session.move( window[ 0 ] + 300, max( 0, window[ 1 ] - 20 ) )
        session.wait_idle( window )
        session.check_picture( name, properties_side, masks = masks )

    def show_fill_page():
        """The Fill tab, third: the first tab takes the focus, and Ctrl+PgDn moves along the tabs."""
        session.click( *first_tab )
        session.wait_idle( window )
        press( 'ctrl+Next', 'ctrl+Next' )

    show_fill_page()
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

    # The pour in memory is as it was (#298). (a) No undo step is left behind: Undo and Redo look as they did before
    session.wait_idle( None )
    undo_redo_after = session.capture( 'undo_redo_after_cancel', UNDO_REDO_REGION )
    session.check( not session.pictures_differ( undo_redo_before, undo_redo_after ),
                   'cancelling the Polygon Manager left an undo step: the Undo button is not as before' )

    # (b) Opened again, the Fill page shows None as at first, with the same picture and the same route to it
    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager again' )
    session.wait_idle( None )
    session.check( session.window_geometry( dialog ) == window, 'the Polygon Manager opened again at another place' )

    # It opens on the Fill page it showed last: one click on that tab, found by its underline, takes the focus to the
    # tab as the first time. The outline preview is masked: the pour is selected on the canvas by now, which the preview
    # draws, as the first Cancel left it.
    underlines = session.horizontal_runs( ( window[ 0 ], window[ 1 ], window[ 2 ], TAB_SEARCH_HEIGHT ), ACCENT,
                                          SHORT_TAB_UNDERLINE_LENGTH )
    session.check( underlines, 'no selected tab underlined in the Polygon Manager opened again' )
    fill_x, fill_y, fill_length = underlines[ 0 ]
    session.click( fill_x + fill_length // 2, fill_y - 15 )
    session.wait_idle( window )
    picture( 'fill_none', masks = ( OUTLINE_PREVIEW, ) )

    # (c) The pour's Modified box is not ticked. The ticked Name filter box shows the reading finds a ticked box
    def drawn_ticked( region ):
        offset_x, offset_y, width, height = region
        return session.horizontal_runs( ( window[ 0 ] + offset_x, window[ 1 ] + offset_y, width, height ), ACCENT,
                                        CHECK_BOX_FILL_LENGTH )

    session.check( drawn_ticked( TICKED_NAME_FILTER_BOX ), 'no ticked box found in the Name filter box' )
    session.check( not drawn_ticked( MODIFIED_CELL ), 'the pour is marked modified after cancelling the manager' )

    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close again' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_fill_page', demo = 'pour_fill' ) )

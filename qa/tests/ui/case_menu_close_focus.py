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
The focus after a menu-bar menu closes (#917, route B8), pinned as main has it today. A menu closing gives the focus
to the canvas without taking it from a control (`wxEVT_MENU_CLOSE` in `EDA_DRAW_FRAME`), so that a Ctrl chord does not
wait for a click: in the PCB editor a footprint is rotated with Shift+R, the View menu is opened from the menu bar and
closed with Esc, and Ctrl+Z, sent with no click in between, undoes the rotation: the board is as an undo from the canvas
leaves it.

This case does not tell the handler from the toolkit: on Linux the toolkit returns the focus to the widget that had it
when a menu closes, and that was the canvas here. What it pins is the result a user sees, which the key router's slice
that moves the focus rules must keep; where the handler is what decides (a focus on nothing, on Windows) the case
cannot reach it from this harness.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The message line at the board's top left names the selected item
MESSAGE_LINE = [ ( 0, 0, 360, 25 ) ]


def case( session, arguments ):
    session.start_editor( 'pcb' )
    board = session.region( 'pcb_board_pours' )
    menu_bar = session.position( 'pcb', 'menu_view' )

    def board_picture( name ):
        session.wait_idle( board )
        return session.capture( name, board )

    def is_same( first, second ):
        return not session.pictures_differ( first, second, masks = MESSAGE_LINE, threshold = 30 )

    known = { window[0] for window in session.mapped_windows() }

    # The undoable change: the footprint rotated by Shift+R, which marks the title as modified
    session.click( *session.position( 'pcb', 'footprint_click' ) )
    selected = board_picture( 'selected' )
    session.key( 'shift+r' )
    session.wait_title( r'\*' )
    rotated = board_picture( 'rotated' )
    session.check( not is_same( selected, rotated ), 'Shift+R changed nothing on the canvas' )

    # The reference: Ctrl+Z from the canvas, with the pointer over the menu bar as it will be below. The undo leaves the
    # footprint selected, so this is the picture an undo from anywhere else must give
    session.move( *menu_bar )
    session.key( 'ctrl+z', refocus = False )
    session.wait_for_change( board, rotated )
    undone = board_picture( 'undone_on_canvas' )
    session.key( 'shift+r', refocus = False )
    session.wait_for_change( board, undone )
    rotated = board_picture( 'rotated_again' )

    # A menu-bar menu opened and closed with Esc changes nothing on the board
    session.click( *menu_bar )
    session.wait_for_popup( known )
    session.key( 'Escape', refocus = False )
    session.wait_for_popup_gone( known )
    session.wait_idle()
    session.check( is_same( rotated, board_picture( 'menu_closed' ) ),
                   'opening and closing the menu changed the board' )

    # Ctrl+Z with no click in between: the chord reaches the editor's tools, and the rotation is undone
    session.key( 'ctrl+z', refocus = False )
    session.wait_for_change( board, rotated )
    session.check( is_same( undone, board_picture( 'undone_after_menu' ) ),
                   'Ctrl+Z after a menu closed did not undo the rotation' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'menu_close_focus' ) )

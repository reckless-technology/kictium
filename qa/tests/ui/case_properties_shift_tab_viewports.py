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
Shift+Tab in the Properties panel of a board with saved viewports (#1027, for #917 routes E1 and A2), pinned as main has
it today. Outside macOS the key is two things: the panel's step back to the property before
(`PROPERTIES_PANEL::stepRow`), and the frame's viewport switcher (`PCB_BASE_EDIT_FRAME::TryBefore`), which opens only
when a viewport has been saved. The panel has it first, as the frame asks for the panels' claims before its own keys.

The case saves two viewports in its copy of the project. With the Properties grid's editor open, Tab and then Shift+Tab
come back to the row they started from, no window opens, and the board stays where it was. Then the control: Shift+Tab
with the focus on the canvas does open the switcher, and letting Shift go applies a viewport, so the view moves.

Shift is held until the result is seen, because the switcher asks for the state of the key. The rows and the board are
compared between captures of this run: there is no reference picture. ui_properties_tab covers the stepping itself.
"""

import contextlib
import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The Reference row's value cell of the Properties grid, and the grid's first rows, as in ui_properties_tab
GRID_ROW_VALUE = ( 1520, 358 )
GRID_ROWS = ( 1300, 330, 300, 200 )

EMPTY_POINT = ( 500, 850 )         # canvas below the board

# Two parts of the board, in nanometers, both much closer than the view the case starts with
VIEWPORTS = [ { 'name': 'left', 'x': 80e6, 'y': 60e6, 'w': 40e6, 'h': 30e6 },
              { 'name': 'right', 'x': 180e6, 'y': 60e6, 'w': 40e6, 'h': 30e6 } ]


def add_viewports( directory ):
    path = os.path.join( directory, 'pic_programmer.kicad_pro' )

    with open( path, encoding = 'utf-8' ) as handle:
        project = json.load( handle )

    project['board']['viewports'] = VIEWPORTS

    with open( path, 'w', encoding = 'utf-8' ) as handle:
        json.dump( project, handle, indent = 2 )


@contextlib.contextmanager
def shift_tab( session ):
    """Press Tab with Shift down, and keep Shift down for the body. The focus is left where it is."""
    session._run( [ 'xdotool', 'keydown', 'shift' ] )

    try:
        session._run( [ 'xdotool', 'key', 'Tab' ] )
        yield
    finally:
        session._run( [ 'xdotool', 'keyup', 'shift' ] )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_viewports():
        directory = original_copy()
        add_viewports( directory )
        return directory

    session.copy_demo = copy_with_viewports
    session.start_editor( 'pcb' )
    board_region = session.region( 'pcb_board' )

    def settled( name, region ):
        session.wait_input_handled()
        return session.capture( name, region )

    def window_ids():
        return { window[0] for window in session.mapped_windows() }

    # The grid's editor open on the Reference row of a footprint, then one row down
    session.click( *session.position( 'pcb', 'footprint_click' ) )
    session.wait_idle()
    session.click( *GRID_ROW_VALUE )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()
    first = settled( 'first_row', GRID_ROWS )
    session.key( 'Tab', refocus = False )
    session.wait_for_change( GRID_ROWS, first )
    second = settled( 'second_row', GRID_ROWS )

    # Shift+Tab is the panel's: it steps back, with no switcher
    board = settled( 'board', board_region )
    known = window_ids()

    with shift_tab( session ):
        session.wait_for_change( GRID_ROWS, second )
        session.wait_input_handled()
        session.check( not window_ids() - known, 'Shift+Tab in the Properties panel opened a window' )

    session.wait_idle()
    session.check( not session.pictures_differ( first, settled( 'first_row_again', GRID_ROWS ) ),
                   'Shift+Tab did not return to the first row' )
    session.check( not session.pictures_differ( board, settled( 'board_after', board_region ) ),
                   'Shift+Tab in the Properties panel moved the view' )

    # The control: on the canvas the same key opens the switcher, so the viewports are there to switch to
    session.click( *EMPTY_POINT )
    session.wait_idle()
    board = settled( 'board_from_canvas', board_region )
    known = window_ids()

    with shift_tab( session ):
        harness.wait_for( lambda: window_ids() - known, 15, 'the viewport switcher for Shift+Tab on the canvas' )
        session.wait_input_handled()

    harness.wait_for( lambda: not window_ids() - known, 15, 'the viewport switcher to close' )
    session.wait_for_change( board_region, board )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'properties_shift_tab_viewports' ) )

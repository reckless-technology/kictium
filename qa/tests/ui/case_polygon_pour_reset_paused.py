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
A paused pour does not outlive its board (#907). Two corners are placed after P G and Tab pauses, so the canvas shows the
pause symbol and the Properties panel shows the pour's rows. File > Revert reloads the board, which resets the tools:
the placement ends, the symbol goes and the panel is the board's again, as before the pour; Tab then does nothing, and
the same keys pause a new pour that looks as the first did. Then the pour is paused once more and the Stackup tab is
opened over the board: leaving the board's tab ends the placement as well, so on coming back the canvas and the panel
are the board's. Esc while paused still resumes: that is the other pour pause cases' to check. No picture is a
reference; each is compared with one taken in this run.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.pour_placement import BOARD_REGION, CORNERS, HUD_MASK, POINTER, POINTER_MASKS

MASKS = POINTER_MASKS + ( HUD_MASK, )


def pause_pour( session, panel ):
    """P G, two corners and Tab: the pour is paused, and the pointer rests clear of it."""
    session.key( 'p', 'g' )
    session.wait_input_handled()

    for corner in CORNERS[:2]:
        session.click( *corner )
        session.wait_input_handled()

    session.move( *POINTER )
    session.key( 'Tab' )
    session.wait_idle( panel )
    session.wait_idle( BOARD_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    panel = session.region( 'properties' )

    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    before = session.capture( 'before', BOARD_REGION )
    board_panel = session.capture( 'board_panel', panel )

    def check_board_as_before( what ):
        session.move( *POINTER )
        session.wait_idle( BOARD_REGION )
        session.wait_idle( panel )
        session.check( not session.pictures_differ( before, session.capture( what + '_canvas', BOARD_REGION ),
                                                    masks = MASKS ),
                       what + ': the canvas is the board\'s, with no pause symbol or corners' )
        session.check( not session.pictures_differ( board_panel, session.capture( what + '_panel', panel ) ),
                       what + ': the Properties panel shows the board\'s own rows' )

    # The first pause, to know what a pause looks like in this run
    pause_pour( session, panel )
    paused_canvas = session.capture( 'paused_canvas', BOARD_REGION )
    session.check( session.pictures_differ( before, paused_canvas, masks = MASKS ), 'the pause symbol is on the canvas' )
    session.check( session.pictures_differ( board_panel, session.capture( 'paused_panel', panel ) ),
                   'the Properties panel shows the paused pour' )

    # File > Revert reloads the board and the confirmation is accepted
    known = { entry[0] for entry in session.mapped_windows() }
    session.key( 'alt+f' )
    session.wait_for_popup( known )
    session.key( 'v' )
    dialog = harness.wait_for( lambda: [ entry for entry in session.mapped_windows()
                                         if entry[0] not in known and entry[4] > 100 and entry[5] > 40 ],
                               15, 'the Revert confirmation' )
    session.key( 'Return', window = dialog[0][0] )
    harness.wait_for( lambda: not [ entry for entry in session.mapped_windows() if entry[0] not in known ], 30,
                      'the Revert confirmation to close' )
    session.wait_idle( panel )

    # The reload leaves the view as the file had it, so it is fitted again
    session.zoom_to_fit( 'pcb' )
    check_board_as_before( 'reverted' )

    # Tab resumes nothing: no placement is left to take it
    session.key( 'Tab' )
    session.wait_idle( panel )
    check_board_as_before( 'tab_after_revert' )

    # A new pour starts afresh, and pauses as the first did
    pause_pour( session, panel )
    session.check( not session.pictures_differ( paused_canvas, session.capture( 'second_paused_canvas', BOARD_REGION ),
                                                masks = MASKS ),
                   'a new pour pauses as the first did, with no corner left from the first' )

    # Leaving the board's tab ends the placement too: the Stackup tab opens over the board, then the board's tab is
    # shown again
    session.key( 'd', 'k' )
    session.wait_input_handled()
    session.wait_idle( None )
    session.key_holding( [ 'ctrl' ], 'Tab' )
    session.wait_idle( None )
    check_board_as_before( 'after_tab_switch' )

    session.key( 'Tab' )
    session.wait_idle( panel )
    check_board_as_before( 'tab_after_switch' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_reset_paused' ) )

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
Esc during Place > Polygon Pour (P G, #298), as Altium's (21.7.2, the answer recorded on #298 on 2026-12-16):

- Esc while placement is paused (Tab) resumes it: the two corners placed and the rubber band to the pointer are as
  before the pause, the Properties panel is the board's again, and nothing is placed;
- a third corner then goes on the same outline;
- Esc while placing closes the pour from the corners so far, as a right-click does, and that is the one step Undo
  takes back.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_polygon_pour_tab_pause import BOARD_REGION, CORNERS, HUD_MASK, POINTER, POINTER_MASKS

MASKS = POINTER_MASKS + ( HUD_MASK, )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    panel = session.region( 'properties_panel_full' )

    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    before = session.capture( 'before', BOARD_REGION )
    board_panel = session.capture( 'board_panel', panel )

    # P G and two corners: the outline so far and its rubber band to the pointer
    session.key( 'p', 'g' )
    session.click( *CORNERS[0] )
    session.click( *CORNERS[1] )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    placing = session.capture( 'placing', BOARD_REGION )

    # Tab pauses; Esc resumes, with the corners and the rubber band as they were and the board's panel back
    session.key( 'Tab' )
    session.wait_idle( panel )
    session.key( 'Escape' )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.wait_idle( panel )
    resumed = session.capture( 'resumed', BOARD_REGION )
    session.check( not session.pictures_differ( placing, resumed, masks = MASKS ),
                   'Esc while paused kept the two corners and the rubber band, and placed nothing' )
    session.check( not session.pictures_differ( board_panel, session.capture( 'resumed_panel', panel ) ),
                   "Esc while paused gave the Properties panel back to the board" )
    session.check_picture( 'escape_while_paused', BOARD_REGION, masks = MASKS )

    # placement goes on: a third corner joins the outline
    session.click( *CORNERS[2] )

    # Esc while placing closes the pour from its three corners. The pointer rests on the last corner until the editor
    # has finished with the Esc: what the tool is sent as the pour is made must not leave snap guides through that
    # corner after the pointer has moved off it (#788). Without the wait the move came first on a loaded machine
    session.key( 'Escape' )
    session.wait_editor_quiet()
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    placed = session.capture( 'placed', BOARD_REGION )
    session.check( session.pictures_differ( before, placed, masks = MASKS ),
                   'Esc while placing put the pour on the board' )
    session.check_picture( 'escape_while_placing', BOARD_REGION, masks = MASKS )

    # The pour is the one step to undo: Undo puts the board back as it was before P G
    session.key( 'Escape' )
    session.key( 'ctrl+z' )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.check( not session.pictures_differ( before, session.capture( 'undone', BOARD_REGION ), masks = MASKS ),
                   'one Undo took the pour back and left the board as before P G' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_escape' ) )

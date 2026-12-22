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
Ctrl+Tab with the focus in the Appearance panel and two document tabs open (#1037, for the key router of #917), pinned
as main has it today: the key is the panel's, for its layer presets, and the tabs do not step.

The Layer Stack Manager is opened, and Ctrl+Tab from it goes back to the board, which shows that the key does step the
tabs from elsewhere. Then, twice, the panel's "Flip board view" check box takes the focus and Ctrl+Tab is pressed:

- The first press applies the second preset of the recently used list, All Layers, which looks as the board did.
- The second applies All Copper Layers, so the board loses its other layers.

The board's tab is the active one after each press. Had the tabs taken the key, the first press would raise the Layer
Stack Manager and the second would bring the board back unchanged.

Almost every control of the panel gives the focus back to the canvas once it has been used. The check box is therefore
pressed and let go beside it, which focuses it and leaves it as it was. The pointer then rests off the canvas. All is
compared by pixels between captures of this run: there is no reference picture.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.layer_stack_manager import Manager
from ui_common.symbol_editor import POINTER_REST

# "Flip board view", the last row of the Appearance panel's Layer Display Options, and a point below it, on the label of
# the presets, where the button is let go
FLIP_CHECK_BOX = ( 1110, 545 )
BESIDE_CHECK_BOX = ( 1110, 582 )

# The board below the heads-up display, whose coordinates follow the pointer
BOARD = ( 35, 260, 985, 360 )

STRIP_WIDTH = 600    # both documents' tabs


def case( session, arguments ):
    session.start_editor( 'pcb', extra_editor = { 'aui': { 'appearance_expand_layer_display': True } } )
    content = session.canvas_rectangle()
    strip_height = session.canvas_shift( 'pcb' )
    strip = ( content[0], content[1] - strip_height, STRIP_WIDTH, strip_height )

    # A second document, and back to the board
    session.key( 'd', 'k' )
    Manager( session, content )
    manager_strip = session.capture( 'manager_strip', strip )
    session.key_holding( [ 'ctrl' ], 'Tab' )
    session.wait_for_change( strip, manager_strip )
    session.move( *POINTER_REST )
    session.wait_idle()
    board_strip = session.capture( 'board_strip', strip )
    all_layers = session.capture( 'all_layers', BOARD )
    windows = [ window[0] for window in session.mapped_windows() ]

    def press_ctrl_tab_in_panel( name ):
        session.drag( *FLIP_CHECK_BOX, *BESIDE_CHECK_BOX )
        session.move( *POINTER_REST )
        session.wait_input_handled()
        session.key_holding( [ 'ctrl' ], 'Tab' )
        session.wait_for_popup_gone( windows )
        session.wait_idle()
        session.check( not session.pictures_differ( board_strip, session.capture( name, strip ) ),
                       'Ctrl+Tab in the Appearance panel stepped the document tabs' )

    press_ctrl_tab_in_panel( 'strip_after_first' )
    session.check( not session.pictures_differ( all_layers, session.capture( 'after_first', BOARD ) ),
                   'the first Ctrl+Tab in the Appearance panel changed the board view' )

    press_ctrl_tab_in_panel( 'strip_after_second' )
    session.wait_for_change( BOARD, all_layers )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'appearance_ctrl_tab' ) )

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
A letter typed with the focus on the document tab strip reaches the PCB editor's tools (#1054, for the key router of
#917). A click on the board's own tab, already the active one, gives the strip the focus. L (`showAppearanceLayers`, in
`common/interaction/default.hotkeys`) then shows the Appearance panel's Layers tab in place of its Objects tab.

No menu holds L, so only the frame's own key handler can deliver it: `EDA_DRAW_FRAME::onRoutedKey`, by the key router's
CANVAS_TOOLS. To prove the case again, set `isDrawingCanvasShown` to false there: the case must time out waiting for L
to change the panel. If it passes, the strip no longer keeps the focus and the case tests nothing, because the harness
cannot read which control has the focus.

The canvas takes the focus from the strip when the pointer enters it, so the pointer rests off the canvas while the key
is typed. It also takes it on any other event it gets, such as the refresh that follows a command, so only the first key
after the click is sure to come by the frame's handler. The case types no second one.

The router's PANEL_FOCUS has no such case: View > Panel Focus holds Shift+F5, and GTK runs the menu item before the
frame sees the key. Its proof is the KeyRouter suite of qa_common.

The panel is compared by pixels between captures of this run: there is no reference picture.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import POINTER_REST

# The Appearance panel's tabs and the first rows below them, and its Objects tab
APPEARANCE_TOP = ( 1060, 105, 240, 200 )
OBJECTS_TAB = ( 1177, 144 )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    def panel( name ):
        session.wait_idle( APPEARANCE_TOP )
        return session.capture( name, APPEARANCE_TOP )

    # The Objects tab, chosen by a click, after which the canvas has the focus
    layers = panel( 'layers_tab' )
    session.click( *OBJECTS_TAB )
    session.wait_for_change( APPEARANCE_TOP, layers )

    # The board's own tab, above the canvas, takes the focus from it
    x, y, _, _ = session.canvas_rectangle()
    session.click( x + 60, y - session.canvas_shift( 'pcb' ) // 2 )
    session.move( *POINTER_REST )
    session.wait_input_handled()

    objects = panel( 'objects_tab' )
    session.key( 'l', refocus = False )
    session.wait_for_change( APPEARANCE_TOP, objects )
    session.check( not session.pictures_differ( layers, panel( 'layers_tab_again' ) ),
                   'L from the document tab strip did not show the Layers tab as it was' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'tab_strip_keys' ) )

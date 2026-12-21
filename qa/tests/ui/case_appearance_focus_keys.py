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
The Appearance panel's own focus keys (#917, route E3), pinned as main has them today. `APPEARANCE_CONTROLS::onCharHook`
takes the keys of `showAppearanceLayers` (L, in `common/interaction/default.hotkeys`) and `showAppearanceObjects`
(Ctrl+D) when they arrive with the focus in the panel. With the Objects tab chosen by a click on it:

- L shows the Layers tab, and a Right arrow after it changes nothing in the panel (it does not step to the Objects tab).
- Ctrl+D shows the Objects tab again.
- Neither key changes the board.

The tabs are compared by the pixels of their strip and of what they list, between captures of this run; the Layers tab
as L shows it is also a reference.

Looks odd, and is pinned as it is: read from the code, the hook handles L by `passOnFocus()`, which hands the focus to
the canvas, and does not show the tab itself, yet the Layers tab does appear, so the action reaches the editor by
another route as well. Which route shows it is not something the harness can see.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The Layers, Objects and Nets tabs of the Appearance panel, and the panel below them as far as the first layers
TABS = ( 1060, 125, 240, 40 )
PANEL_TOP = ( 1060, 105, 240, 200 )
OBJECTS_TAB = ( 1177, 144 )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    def panel( name ):
        session.wait_input_handled()
        return session.capture( name, PANEL_TOP )

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    # The Objects tab chosen by a click, which leaves the focus in the panel; the pointer goes to the canvas
    session.click( *OBJECTS_TAB )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    objects = panel( 'objects_tab' )
    objects_strip = session.capture( 'objects_strip', TABS )

    # L shows the Layers tab
    session.key( 'l', refocus = False )
    session.wait_for_change( PANEL_TOP, objects )
    layers = panel( 'layers_tab' )
    session.check_picture( 'layers_after_l', PANEL_TOP )

    # Right leaves the Layers tab shown
    session.key( 'Right', refocus = False )
    session.check( is_same( layers, panel( 'layers_after_right' ) ), 'Right after L stepped to another tab' )

    # Ctrl+D shows the Objects tab again
    session.key( 'ctrl+d', refocus = False )
    session.wait_for_change( PANEL_TOP, layers )
    session.check( is_same( objects_strip, session.capture( 'objects_strip_again', TABS ) ),
                   'Ctrl+D did not show the Objects tab' )

    session.check( '*' not in session.window_title(), 'a focus key of the Appearance panel modified the board' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'appearance_focus_keys' ) )

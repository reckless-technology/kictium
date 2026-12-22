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
The keys of `showAppearanceLayers` (L, in `common/interaction/default.hotkeys`) and `showAppearanceObjects` (Ctrl+D)
from the canvas and from inside the Appearance panel (#917, route E3), pinned as main has them today.

After a click on one of the panel's tabs the focus is on the canvas: `APPEARANCE_CONTROLS` hands it back once the page
has changed. With the Objects tab chosen that way, the keys reach the editor's own actions:

- L shows the Layers tab, and a Right arrow after it changes nothing in the panel (it does not step to the Objects tab).
- Ctrl+D shows the Objects tab again.

The list on the Nets tab does keep the focus after a click, so a key typed there goes to the panel first, and
`APPEARANCE_CONTROLS::onCharHook` (E3) takes these two:

- Ctrl+D shows the Objects tab.
- L leaves the Nets tab shown and gives the focus back to the canvas, so a second L shows the Layers tab.

No key changes the board. The pointer rests off the canvas while the keys are typed: the canvas takes the focus from the
list when the pointer enters it (#1032). The tabs are compared by the pixels of their strip and of what they list,
between captures of this run; the Layers tab as L shows it is also a reference.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import POINTER_REST

# The Layers, Objects and Nets tabs of the Appearance panel, and the panel below them as far as the first layers
TABS = ( 1060, 125, 240, 40 )
PANEL_TOP = ( 1060, 105, 240, 200 )
OBJECTS_TAB = ( 1177, 144 )
NETS_TAB = ( 1248, 144 )

# A net's name in the list on the Nets tab, right of its color and visibility columns
NET_NAME = ( 1160, 260 )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    def panel( name ):
        session.wait_input_handled()
        return session.capture( name, PANEL_TOP )

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    def focus_nets_list( name ):
        # The Nets tab, then a net's name in its list, which takes the focus
        before = session.capture( name + '_before', TABS )
        session.click( *NETS_TAB )
        session.wait_for_change( TABS, before )
        session.click( *NET_NAME )
        session.move( *POINTER_REST )
        session.wait_input_handled()
        return session.capture( name, TABS )

    # The Objects tab chosen by a click, after which the canvas has the focus
    session.click( *OBJECTS_TAB )
    session.move( *POINTER_REST )
    objects = panel( 'objects_tab' )
    objects_strip = session.capture( 'objects_strip', TABS )

    # L shows the Layers tab
    session.key( 'l', refocus = False )
    session.wait_for_change( PANEL_TOP, objects )
    layers = panel( 'layers_tab' )
    layers_strip = session.capture( 'layers_strip', TABS )
    session.check_picture( 'layers_after_l', PANEL_TOP )

    # Right leaves the Layers tab shown
    session.key( 'Right', refocus = False )
    session.check( is_same( layers, panel( 'layers_after_right' ) ), 'Right after L stepped to another tab' )

    # Ctrl+D shows the Objects tab again
    session.key( 'ctrl+d', refocus = False )
    session.wait_for_change( PANEL_TOP, layers )
    session.check( is_same( objects_strip, session.capture( 'objects_strip_again', TABS ) ),
                   'Ctrl+D did not show the Objects tab' )

    # From the Nets list, Ctrl+D shows the Objects tab
    nets_strip = focus_nets_list( 'nets_strip' )
    session.key( 'ctrl+d', refocus = False )
    session.wait_for_change( TABS, nets_strip )
    session.wait_input_handled()
    session.check( is_same( objects_strip, session.capture( 'objects_strip_from_list', TABS ) ),
                   'Ctrl+D in the Nets list did not show the Objects tab' )

    # From the Nets list, L leaves the tab as it is and gives the canvas the focus, so L again shows the Layers tab
    nets_strip = focus_nets_list( 'nets_strip_again' )
    session.key( 'l', refocus = False )
    session.wait_input_handled()
    session.check( is_same( nets_strip, session.capture( 'nets_strip_after_l', TABS ) ),
                   'L in the Nets list changed the tab' )
    session.key( 'l', refocus = False )
    session.wait_for_change( TABS, nets_strip )
    session.wait_input_handled()
    session.check( is_same( layers_strip, session.capture( 'layers_strip_after_second_l', TABS ) ),
                   'the second L did not show the Layers tab' )

    session.check( '*' not in session.window_title(), 'a focus key of the Appearance panel modified the board' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'appearance_focus_keys' ) )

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
The schematic wire right-click: in the schematic editor under the Altium-style profile, a right-click on a wire of
pic_programmer selects it and shows a context menu with Wire Actions.

The menu is a window of its own; it is found through the window list (a new top-level window at the pointer) as well as
captured. The capture of a menu under Xvfb works because it is taken from the screen, not from the menu's own window.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness



def case( session, arguments ):
    session.start_editor( 'sch' )
    before = { window[0] for window in session.mapped_windows() }

    # a point on the long vertical wire that leaves the VPP_ON net, at the fixed zoom
    wire_point = session.position( 'sch', 'wire_point' )
    session.click( *wire_point, button = 3 )

    def menu_windows():
        return [ window for window in session.mapped_windows()
                 if window[0] not in before and window[4] > 100 and window[5] > 100 ]

    popup = harness.wait_for( menu_windows, 10, 'the context menu window' )
    # the menu is as tall as the screen allows below the pointer, so a long one is moved up to fit
    popup_height = popup[0][5]
    session.check( abs( popup[0][2] - wire_point[0] ) <= 4
                   and ( abs( popup[0][3] - wire_point[1] ) <= 4
                         or popup[0][3] + popup_height <= session.window_size( session.window_id )[1] ),
                   'the context menu is not at the pointer: %r' % ( popup[0], ) )

    session.check_picture( 'selected_wire', session.region( 'properties' ) )
    # the menu opens at the pointer, or above it when it is too tall, and runs to the right of it
    session.check_picture( 'menu', ( wire_point[0] - 50, popup[0][3] - 60, 360, popup_height + 20 ) )

    session.key( 'Escape' )
    harness.wait_for( lambda: not menu_windows(), 10, 'the context menu to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'wire_menu' ) )

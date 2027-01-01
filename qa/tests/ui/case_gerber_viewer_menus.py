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
The Gerber viewer's menu bar and keys (#900). The viewer opens a small top copper layer. Captured: the menu bar and the
View menu, clicked open. V U M (View, Units, Mils) is then typed as a key sequence and the View > Units submenu is
opened, where Mils has the check: the sequence went through the tree's mnemonics, and the menu's checks follow the
state.

The harness knows two editors by name; the viewer is added to its table here, for this case, so the harness is
untouched.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The viewer is a program of its own (kictium-gbr, in the build tree's gbr directory), and its demo is the one layer
harness.UiSession.EDITORS[ 'gbr' ] = ( 'gbr', r'Gerber Viewer', 'top_copper.gbr' )

# The menu bar, and the menu a click on a title opens under it
MENU_BAR = ( 0, 0, 420, 28 )
MENU_REGION = ( 0, 0, 520, 520 )

# The titles of the bar, File, View, Tools, Preferences and Help (measured at 1600 x 1000)
VIEW_TITLE = ( 62, 14 )
UNITS_ENTRY = ( 80, 231 )

# The Units submenu's own area, right of the View menu (whose right edge is at 347): only the open submenu changes it
UNITS_SUBMENU = ( 360, 222, 100, 70 )


def case( session, arguments ):
    session.launch( 'gbr' )
    session.wait_idle()

    session.check_picture( 'menu_bar', MENU_BAR )

    known = session.open_menu( *VIEW_TITLE )
    session.wait_idle()
    session.check_picture( 'view_menu', MENU_REGION )

    # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
    session.click( *VIEW_TITLE )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    # A frame can drop the first key after a menu closes (#266), so the frame has the focus before a sequence starts
    session.raise_window( session.window_id )
    session.wait_idle()

    session.key( 'v', 'u', 'm' )
    session.wait_idle()

    known = session.open_menu( *VIEW_TITLE )
    session.wait_idle()
    # The pointer rests on Units, which GTK opens on hover; a click can land after that and close it again (#958)
    submenu_closed = session.capture( 'units_submenu_closed', UNITS_SUBMENU )
    session.move( *UNITS_ENTRY )
    session.wait_for_change( UNITS_SUBMENU, submenu_closed )
    session.wait_idle()
    session.check_picture( 'units_submenu', MENU_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'gerber_viewer_menus', demo = 'gerber_viewer' ) )

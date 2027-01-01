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
The project manager's menu bar and keys (#902). The manager opens the demo project. Captured: the menu bar and the View
menu, clicked open. V P L (View, Panels, Local History) is then typed as a key sequence, and the Local History pane must
appear where it docks, under the project tree: the sequence reached the manager, a frame with no canvas, through the
tree's mnemonics. Last, View > Panels is opened, where Local History has the check.

The harness knows two editors by name; the manager is added to its table here, for this case, so the harness is
untouched.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The manager is the program kictium (in the build tree's kicad directory), on the demo's project file; its window's
# title ends in the version
harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'pic_programmer.kicad_pro' )

# Inside the manager's window: the menu bar, and the menu a click on a title opens under it
MENU_BAR = ( 0, 0, 520, 28 )
MENU_REGION = ( 0, 0, 560, 320 )

# The titles of the bar are File, Edit, View, Tools, Preferences and Help. View follows File and Edit, each about as
# wide as the Gerber viewer's File and View (its View is at 62, measured at 1600 x 1000); Panels is View's first entry
VIEW_TITLE = ( 100, 14 )
PANELS_ENTRY = ( 140, 42 )

# The Panels submenu's own area, right of the View menu (whose right edge is at 297): only the open submenu changes it
PANELS_SUBMENU = ( 305, 30, 140, 50 )

PANE_SECONDS = 15


def case( session, arguments ):
    manager = session.launch( 'kicad' )
    session.wait_idle()

    x, y, width, height = session.window_geometry( manager )

    def inside( region ):
        return ( x + region[0], y + region[1], region[2], region[3] )

    def at( point ):
        return ( x + point[0], y + point[1] )

    # Where the Local History pane docks: the left column, between the project tree and the Version Control pane, which
    # move apart for it. The region holds its title and column headers (measured on Linux at the fixed 1600x1000
    # window); before the pane is shown, the same pixels are the tree's empty lower part
    pane_region = ( x + 35, y + 340, 480, 60 )

    session.check_picture( 'menu_bar', inside( MENU_BAR ) )

    known = session.open_menu( *at( VIEW_TITLE ) )
    session.wait_idle()
    session.check_picture( 'view_menu', inside( MENU_REGION ) )

    # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
    session.click( *at( VIEW_TITLE ) )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    # A frame can drop the first key after a menu closes (#266), so the frame has the focus before a sequence starts
    session.raise_window( manager )
    session.wait_idle()

    before = os.path.join( session.work_dir, 'pane_before_sequence.png' )

    with open( before, 'wb' ) as handle:
        handle.write( session.grab( pane_region ) )

    session.key( 'v', 'p', 'l', window = manager )

    try:
        session.wait_for_change( pane_region, before, timeout = PANE_SECONDS )
    except harness.CaseFailure as failure:
        raise harness.CaseFailure( 'V P L did not show the Local History pane under the project tree in %d s (%s): the '
                                   'key sequence did not reach the project manager' % ( PANE_SECONDS, failure ) )

    session.wait_idle()
    session.check_picture( 'local_history_pane', pane_region )

    known = session.open_menu( *at( VIEW_TITLE ) )
    session.wait_idle()
    # The pointer rests on Panels, which GTK opens on hover; a click can land after that and close it again (#958)
    submenu_closed = session.capture( 'panels_submenu_closed', inside( PANELS_SUBMENU ) )
    session.move( *at( PANELS_ENTRY ) )
    session.wait_for_change( inside( PANELS_SUBMENU ), submenu_closed )
    session.wait_idle()
    session.check_picture( 'panels_submenu', inside( MENU_REGION ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'project_manager_menus' ) )

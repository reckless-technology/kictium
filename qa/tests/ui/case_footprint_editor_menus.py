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
The footprint editor's menu bar and keys (#303, piece 1). Tools > Footprint Editor (T F) in the PCB editor opens it.
Captured: the bar (File, Edit, View, Project, Place, Tools, Reports, Window, Help, with no Design and no Route) and the
Tools, Place and Project menus with a footprint open. The key sequences T R and T B open Footprint Properties, and Esc closes it.
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor

# A menu hangs from its title: its entries are captured from the bar down
MENU_REGION = ( 120, 28, 520, 440 )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    session.check_picture( 'menu_bar', editor.MENU_BAR )

    # Load a footprint with a double click on its row, so that the entries that need one are enabled
    tab_strip = ( 292, 70, 400, 28 )
    session.click( *editor.FOOTPRINT_ROWS['TO-92'] )
    before = session.capture( 'tab_strip_before', tab_strip )
    session.double_click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_for_change( tab_strip, before )
    session.wait_idle()
    session.check_picture( 'tab_strip', tab_strip )

    for name in ( 'tools', 'place', 'project' ):
        known = session.open_menu( *editor.MENUS[name] )
        session.wait_idle()
        session.check_picture( name + '_menu', MENU_REGION )

        # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
        session.click( *editor.MENUS[name] )
        session.wait_for_popup_gone( known )
        session.wait_idle()

    # T R opens Footprint Properties, and T B the same dialog on its 3D Models tab
    for keys, name in ( ( ( 't', 'r' ), 'properties' ), ( ( 't', 'b' ), 'models' ) ):
        before = { window[0] for window in session.mapped_windows() }
        session.key( *keys )

        def dialog():
            return [ window for window in session.mapped_windows()
                     if window[0] not in before and window[4] > 300 and window[5] > 300 ]

        found = harness.wait_for( dialog, 30, 'the %s dialog for %s' % ( name, ' '.join( keys ) ) )
        session.wait_idle()
        title = found[0][1]
        session.check( 'Properties' in title, 'T %s opened a window titled %r, not Footprint Properties' % ( keys[1], title ) )
        # the tabs of the dialog show which page it opened on: General for T R, 3D Models for T B
        session.check_picture( name + '_tabs', ( found[0][2], found[0][3] + 4, 700, 58 ) )
        # Esc closes the dialog, after one more for a cell of its grid that is being edited
        dialog_id = found[0][0]

        def is_gone():
            return dialog_id not in { window[0] for window in session.mapped_windows() }

        session.raise_window( dialog_id )
        session.move( found[0][2] + found[0][4] // 2, found[0][3] + 10 )

        for attempt in range( 4 ):
            session.key( 'Escape', window = dialog_id )
            deadline = time.monotonic() + 5

            while time.monotonic() < deadline and not is_gone():
                time.sleep( 0.2 )

            if is_gone():
                break

        if not is_gone():
            print( 'WINDOWS', session.mapped_windows(), dialog_id )
            session.capture( 'stuck', None )
        session.check( is_gone(), 'Esc did not close the %s dialog' % name )
        session.wait_idle()


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_editor_menus' ) )

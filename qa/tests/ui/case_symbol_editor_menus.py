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
The symbol editor's menu bar and keys (#303, piece 1). Ctrl+Shift+E on op-amp U2A in the schematic editor opens its
library symbol (74LS125, four units) in the symbol editor. Captured: the bar (File, Edit, View, Project, Place, Tools,
Reports, Window, Help, with no Design and no Simulate) and the Tools, Place and Project menus. T U (Update Schematics)
opens the schematic editor's Update Symbols from Library with the symbol's library identifier; T W (New Part) adds a
fifth unit to the toolbar's unit list and T V (Remove Part) takes it away again (both toolbars captured).
"""

import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The bar has the footprint editor's titles in the same order, so the titles are where they are there
MENU_BAR = ( 0, 0, 480, 28 )
MENUS = { 'file': ( 19, 14 ), 'edit': ( 59, 14 ), 'view': ( 103, 14 ), 'project': ( 157, 14 ), 'place': ( 213, 14 ),
          'tools': ( 262, 14 ), 'reports': ( 320, 14 ), 'window': ( 388, 14 ), 'help': ( 446, 14 ) }

# A menu hangs from its title: its entries are captured from the bar down
MENU_REGION = ( 120, 28, 520, 440 )

# The top toolbar, which holds the unit list
TOOLBAR = ( 0, 28, 1600, 44 )


def open_symbol_editor( session ):
    """Start the schematic editor, open U2A's library symbol in the symbol editor, and make its window the case's."""
    session.start_editor( 'sch' )
    session.click( *session.position( 'sch', 'symbol_click' ) )
    session.wait_idle()
    session.key( 'ctrl+shift+e' )

    window = session.wait_for_window( r'Symbol Editor', 90 )
    session._run( [ 'xdotool', 'windowsize', str( window ), '1600', '1000' ] )
    session._run( [ 'xdotool', 'windowmove', str( window ), '0', '0' ] )
    session.schematic_window = session.window_id
    session.window_id = window
    session.raise_window( window )
    session.wait_idle()


def new_windows( session, before, minimum = 300 ):
    return [ window for window in session.mapped_windows()
             if window[0] not in before and window[4] > minimum and window[5] > minimum // 2 ]


def close_with_escape( session, window_id, name ):
    def is_gone():
        return window_id not in { window[0] for window in session.mapped_windows() }

    session.raise_window( window_id )

    for attempt in range( 4 ):
        session.key( 'Escape', window = window_id )
        deadline = time.monotonic() + 5

        while time.monotonic() < deadline and not is_gone():
            time.sleep( 0.2 )

        if is_gone():
            break

    session.check( is_gone(), 'Esc did not close the %s dialog' % name )
    session.wait_idle()


def case( session, arguments ):
    open_symbol_editor( session )

    session.check_picture( 'menu_bar', MENU_BAR )

    for name in ( 'tools', 'place', 'project' ):
        session.click( *MENUS[name] )
        session.wait_idle()
        session.check_picture( name + '_menu', MENU_REGION )

        # A second click on the title closes the menu (Esc is sent to the window, not to the menu that has the grab)
        session.click( *MENUS[name] )
        session.wait_idle()

    # A frame can drop the first key after a menu closes (#266), so the frame has the focus before a sequence starts
    session.raise_window( session.window_id )
    session.wait_idle()

    # T U: the schematic editor's Update Symbols from Library, matching the library identifier of the symbol
    before = { window[0] for window in session.mapped_windows() }
    session.key( 't', 'u' )
    found = harness.wait_for( lambda: new_windows( session, before ), 30, 'the Update Symbols dialog for T U' )
    session.wait_idle()
    title = found[0][1]
    session.check( 'Update Symbols' in title, 'T U opened a window titled %r, not Update Symbols' % title )
    # the top of the dialog holds the choice of symbols to update, with the identifier in its box
    session.check_picture( 'update_symbols', ( found[0][2], found[0][3], 700, 260 ) )
    close_with_escape( session, found[0][0], 'Update Symbols' )

    session.raise_window( session.window_id )
    session.wait_idle()

    # T W adds a unit, which the unit list shows; T V removes the unit shown, the new one, and the list is as it was
    four_units = session.capture( 'toolbar_four_units', TOOLBAR )
    session.key( 't', 'w' )
    session.wait_for_change( TOOLBAR, four_units )
    # the unit list changes first; Undo and Redo follow on a later idle event
    session.wait_idle( TOOLBAR )
    session.check_picture( 'toolbar_new_part', TOOLBAR )

    # (Undo is enabled now, so the toolbar is compared with a reference of its own rather than the first picture)
    five_units = session.capture( 'toolbar_five_units', TOOLBAR )
    session.key( 't', 'v' )
    session.wait_for_change( TOOLBAR, five_units )
    # the unit list changes first; Undo and Redo follow on a later idle event
    session.wait_idle( TOOLBAR )
    session.check_picture( 'toolbar_removed_part', TOOLBAR )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_editor_menus' ) )

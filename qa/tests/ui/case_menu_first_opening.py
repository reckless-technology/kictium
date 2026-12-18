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
A menu is as wide the first time it opens as every time after (#755). The symbol editor's Tools menu is opened three
times from the menu bar; each time the popup window's width is read from its geometry and its picture is captured. The
three widths must be equal, and so must the three pictures: the first opening used to be sized before the menu's items
and hotkey text were brought up to date, which left it narrower, with its shortcut column further left, than the
openings that followed.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import case_symbol_editor_menus as symbol_editor_menus
import kicad_ui_harness as harness

OPENINGS = 3


def case( session, arguments ):
    symbol_editor_menus.open_symbol_editor( session )

    widths = []
    pictures = []

    for opening in range( OPENINGS ):
        before = { window[0] for window in session.mapped_windows() }
        session.click( *symbol_editor_menus.MENUS['tools'] )

        def menu_windows():
            return [ window for window in session.mapped_windows()
                     if window[0] not in before and window[4] > 100 and window[5] > 100 ]

        popup = harness.wait_for( menu_windows, 10, 'the Tools menu, opening %d' % ( opening + 1 ) )[0]
        session.wait_idle( None )

        # The popup window's geometry, read again after the menu has settled
        popup = [ window for window in menu_windows() if window[0] == popup[0] ][0]
        widths.append( popup[4] )
        pictures.append( session.capture( 'tools_opening_%d' % ( opening + 1 ),
                                          ( popup[2], popup[3], popup[4], popup[5] ) ) )

        # A second click on the title closes the menu
        session.click( *symbol_editor_menus.MENUS['tools'] )
        harness.wait_for( lambda: not menu_windows(), 10, 'the Tools menu to close, opening %d' % ( opening + 1 ) )
        session.wait_idle()

    session.check( len( set( widths ) ) == 1,
                   'the Tools menu is %r pixels wide on its %d openings, not the same each time'
                   % ( widths, OPENINGS ) )

    for opening in range( 1, OPENINGS ):
        session.check( not session.pictures_differ( pictures[0], pictures[opening] ),
                       'the Tools menu looks different on opening %d than on the first' % ( opening + 1 ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'menu_first_opening' ) )

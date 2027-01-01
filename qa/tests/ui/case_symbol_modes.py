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
Tools > Mode in the symbol editor (#303, P4): Altium's modes are KiCad's body styles. The case opens the demo's 74LS125
as ui_symbol_editor_menus does; it has one body style. Captured:

- the Mode submenu (Tools, then a click on Mode): Previous, Next, Rename, Add, Remove, then Normal, checked;
  Previous, Next, Rename and Remove disabled;
- the toolbar after T E A adds a mode, the body style list showing Mode 1;
- the Mode submenu again, listing Normal and Mode 1, Mode 1 checked, every entry enabled;
- the toolbar after T E P shows the previous mode, Normal, and after T E N the next, Mode 1 again;
- the toolbar after T E M removes Mode 1, as it was before T E A.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import MENU_REGION, MENUS, TOOLBAR, open_symbol_editor

# The Tools menu with its Mode submenu beside it (the submenu's right edge at 558 on CI, with room for a longer name)
MODE_MENU_REGION = ( 120, 28, 460, 440 )

# The Mode submenu's own area, right of the Tools menu, whose right edge is at 362 in MODE_MENU_REGION: the open
# submenu is the only thing that changes it, where the Mode row's own highlight changes the whole region at once (#956)
MODE_SUBMENU_REGION = ( MODE_MENU_REGION[0] + 370, MODE_MENU_REGION[1] + 190, 85, 160 )

# The Mode row of the open Tools menu, on screen: ( 167, 178 ) in the tools_menu picture, whose region starts at
# MENU_REGION's corner (measured on CI), one menu row (27) lower for Symbol Wizard above it
MENU_ROW_HEIGHT = 27
MODE_ROW = ( MENU_REGION[0] + 167, MENU_REGION[1] + 178 + MENU_ROW_HEIGHT )


def mode_menu_picture( session, name ):
    """
    Open Tools, then Mode by resting the pointer on its row, take the picture, and close the menus. A letter typed
    with a menu open goes to the menu bar's own mnemonics, not to the open menu's entries.
    """
    known = session.open_menu( *MENUS['tools'] )
    session.wait_idle()
    session.capture( name + '_tools_open', MODE_MENU_REGION )
    submenu_closed = session.capture( name + '_submenu_closed', MODE_SUBMENU_REGION )
    # The submenu is opened by the pointer resting on its row, as GTK opens it on hover: a click races that, and when
    # the hover has opened it first the click closes it again, leaving the row lit and no submenu (#956)
    session.move( *MODE_ROW )
    session.wait_for_change( MODE_SUBMENU_REGION, submenu_closed )
    session.wait_idle()
    session.check_picture( name, MODE_MENU_REGION )

    # A second click on the title closes the menus (Esc goes to the window, not to the menu that has the grab)
    session.click( *MENUS['tools'] )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    # A frame can drop the first key after a menu closes (#266)
    session.raise_window( session.window_id )
    session.wait_idle()


def toolbar_after( session, keys, name ):
    """Type a key sequence and take the toolbar once its body style list has changed."""
    before = session.capture( name + '_before', TOOLBAR )
    session.key( *keys )
    session.wait_for_change( TOOLBAR, before )
    session.wait_idle( TOOLBAR )
    session.check_picture( name, TOOLBAR )


def case( session, arguments ):
    open_symbol_editor( session )

    mode_menu_picture( session, 'mode_menu_one_mode' )

    toolbar_after( session, ( 't', 'e', 'a' ), 'toolbar_mode_added' )
    mode_menu_picture( session, 'mode_menu_two_modes' )

    toolbar_after( session, ( 't', 'e', 'p' ), 'toolbar_previous_mode' )
    toolbar_after( session, ( 't', 'e', 'n' ), 'toolbar_next_mode' )
    toolbar_after( session, ( 't', 'e', 'm' ), 'toolbar_mode_removed' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_modes' ) )

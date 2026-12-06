#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
The layer tab menu (#221): a right-click on the F.Cu tab shows the entries Altium Designer 21.7.2 has, in its order, the
first two naming the tab. The menu and the submenus Hide Layers, Show Layers and Layer Tabs options are captured, and
the picture is read against the capture's list (see layer_tab_menu_steps.MENU_ENTRIES): Hide, Highlight, Hide Layers,
Show Layers, Layer Stack Manager, Configure Drill Symbols, Layer Drawing Order, Layer Tabs options, the three name
lengths, Show Layer Numbers and Flipped. Layer Stack Manager opens the Stackup tab.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import layer_tab_menu_steps as steps


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    popup = steps.open_tab_menu( session )
    region = steps.menu_region( popup )
    session.check_picture( 'menu', region )

    # the submenus open with the right arrow
    for entry in ( 'hide_layers', 'show_layers', 'layer_tab_options' ):
        steps.walk_to( session, entry )
        session.key( 'Right' )
        session.wait_idle()
        session.check_picture( entry, region )
        session.key( 'Left' )
        session.wait_idle()

    steps.close_menu( session )

    # Layer Stack Manager opens the Stackup tab (#247, #443), the same tab as Design > Layer Stack Manager
    content = session.canvas_rectangle()
    steps.open_tab_menu( session )
    steps.choose( session, 'layer_stack_manager' )
    session.move( content[ 0 ] + 300, content[ 1 ] + content[ 3 ] - 20 )
    session.wait_idle( content )
    session.check_picture( 'layer_stack_manager', content )


if __name__ == '__main__':
    # GTK shows the pictures on menu items only when it is told to (the suite's fixed settings leave them off), so the
    # color swatches of Hide and Highlight show in this case alone
    harness.UiSession.GTK_SETTINGS += '\ngtk-menu-images=true\n'
    sys.exit( harness.run_case( case, 'layer_tab_menu' ) )

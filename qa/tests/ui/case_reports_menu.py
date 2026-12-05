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
Reports > Bill of Materials (R L) and Reports > Netlist Status (R N), issue 302. The bill of materials is the PCB
editor's own footprint fields table, on its Export tab; Netlist Status is a report box of its own, with the totals, then a
line for each net with its routed length and what is left to route. Both are reached by the menu's mnemonics, so the
case also checks the letters.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOM_TITLE = r'^Footprint Fields Table'
STATUS_TITLE = r'^Netlist Status$'

EMPTY_CANVAS = ( 900, 850 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle()

    # Netlist Status: the report box, with Copy and Save, closed by Escape
    session.key( 'r', 'n' )
    status = session.wait_for_window( STATUS_TITLE )
    session.wait_idle()
    session.check_picture( 'netlist_status', session.window_geometry( status ) )
    session.key( 'Escape', window = status )
    harness.wait_for( lambda: not session.search_windows( STATUS_TITLE ), 10, 'the Netlist Status box to close' )
    session.wait_idle()

    # Bill of Materials: the footprint fields table, on its Export tab
    session.key( 'r', 'l' )
    bom = session.wait_for_window( BOM_TITLE )
    session.wait_idle()
    session.check_picture( 'bill_of_materials', session.window_geometry( bom ) )
    session.key( 'Escape', window = bom )
    harness.wait_for( lambda: not session.search_windows( BOM_TITLE ), 10, 'the bill of materials to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'reports_menu' ) )

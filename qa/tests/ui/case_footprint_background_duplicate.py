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
A footprint duplicated from the library tree while it is edited in a tab that is not the active one is duplicated as
edited, not as its file on disk has it (#1142).
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor

# The library tree's filter box, and the row of the one footprint left under the library when it holds "TO-92"
FILTER_BOX = ( 110, 100 )
FILTERED_ROW = ( 60, 184 )
# Duplicate Footprint in the menu which a right click on that row opens
DUPLICATE_ENTRY = ( 152, 420 )
# Empty canvas
CANVAS_POINT = ( 800, 500 )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    # TO-92 in a tab of its own, every pad of it deleted and not saved
    session.double_click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_idle()
    session.double_click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_idle()
    session.click( *CANVAS_POINT )
    session.key( 'ctrl+a' )
    session.key( 'Delete' )
    session.wait_idle()

    # Another footprint becomes the active tab
    session.double_click( *editor.FOOTPRINT_ROWS['RV2X4'] )
    session.wait_idle()

    # TO-92 found by the tree's filter, and duplicated from its context menu, which does not open it
    session.click( *FILTER_BOX )
    session.key( 't', 'o', 'minus', '9', '2' )
    session.wait_idle()
    session.open_menu( *FILTERED_ROW, button = 3 )
    session.wait_idle()
    session.click( *DUPLICATE_ENTRY )

    path = os.path.join( session.project_directory, 'libs', 'pic_programmer_fp.pretty', 'TO-92_1.kicad_mod' )
    harness.wait_for( lambda: os.path.exists( path ), 30, 'the duplicate of TO-92' )

    with open( path, 'r' ) as handle:
        text = handle.read()

    session.check( '(pad ' not in text, 'the duplicate has the pads of the file on disk, not the edited footprint' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_background_duplicate' ) )

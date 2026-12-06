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
The Polygon Manager (T G M): the list shows Area, Shelved and Modified beside Name, Net and Layers, and has Shelve and
Restore buttons. The demo board's pour is listed as poured (Shelved No, Modified No); Shelve marks it shelved, Restore
brings it back and marks it modified, the row saying so in words as well as in anything else.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
# Where things are in the dialog, from its top left corner: the list's one row, the table, and the two buttons under it
LIST_ROW = ( 100, 127 )
LIST_REGION = ( 0, 88, 470, 55 )
SHELVE = ( 280, 932 )
RESTORE = ( 370, 932 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( 500, 450 )

    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    x, y, width, height = session.window_geometry( dialog )
    window = ( x, y, width, height )
    table = ( x + LIST_REGION[ 0 ], y + LIST_REGION[ 1 ], LIST_REGION[ 2 ], LIST_REGION[ 3 ] )
    session.check_picture( 'listed', table )

    # the list's first row is the pour; select it, shelve it and restore it
    session.click( x + LIST_ROW[ 0 ], y + LIST_ROW[ 1 ] )
    session.click( x + SHELVE[ 0 ], y + SHELVE[ 1 ] )
    session.wait_idle( window )
    session.check_picture( 'shelved', table )

    session.click( x + RESTORE[ 0 ], y + RESTORE[ 1 ] )
    session.wait_idle( window )
    session.check_picture( 'restored', table )

    session.key( 'Escape' )



if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_manager' ) )

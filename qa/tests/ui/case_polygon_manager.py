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
The Polygon Manager (T G M): the list shows Area beside Name, Net and Layers, then check boxes for Shelved, Modified,
Locked and Ignore On-Line DRC Violations (#298). The demo board's pour is listed as poured: no box ticked. Ticking its
Shelved box shelves it; clearing it brings it back unpoured, which ticks Modified; ticking Locked and Ignore On-Line
DRC Violations ticks them and leaves the rest. The menus under the list (Repour..., Shelving..., Locking...,
Violations...) make the same changes; what they act on is the unit test PolygonPours.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
# Where things are in the dialog, from its top left corner: the table with its one row, and that row's check boxes
LIST_REGION = ( 0, 88, 625, 55 )
SHELVED_BOX = ( 355, 127 )
LOCKED_BOX = ( 497, 127 )
IGNORE_BOX = ( 575, 127 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.move( 500, 450 )

    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    x, y, width, height = session.window_geometry( dialog )
    window = ( x, y, width, height )
    table = ( x + LIST_REGION[ 0 ], y + LIST_REGION[ 1 ], LIST_REGION[ 2 ], LIST_REGION[ 3 ] )
    session.check_picture( 'listed', table )

    # the list's one row is the pour: shelve it by its box, and bring it back
    session.click( x + SHELVED_BOX[ 0 ], y + SHELVED_BOX[ 1 ] )
    session.wait_idle( window )
    session.check_picture( 'shelved', table )

    session.click( x + SHELVED_BOX[ 0 ], y + SHELVED_BOX[ 1 ] )
    session.wait_idle( window )
    session.check_picture( 'restored', table )

    # lock it and ignore its on-line violations
    session.click( x + LOCKED_BOX[ 0 ], y + LOCKED_BOX[ 1 ] )
    session.click( x + IGNORE_BOX[ 0 ], y + IGNORE_BOX[ 1 ] )
    session.wait_idle( window )
    session.check_picture( 'locked', table )

    session.key( 'Escape' )



if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_manager' ) )

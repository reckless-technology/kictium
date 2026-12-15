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
The Polygon Manager's second row of buttons (#298): on a board with three pours, GND Top and the smaller GND Corner on
F.Cu and GND Bottom on B.Cu, the list has a Class column and, under it, New Polygon From..., New Clearance Rule..., New
Connect Style... and Polygon Class.... New Clearance Rule... offers the selected pour; choosing it asks for the
clearance, which is cancelled. Auto Generate puts GND Corner, the smallest and last, first in the list; GND Top and
GND Bottom, of equal area, keep their order. New Polygon From... Board Outline adds a fourth pour to the list.
Cancelling the manager writes neither the board nor the project's design rules file. What the rules hold and do to a
fill is the unit test PourRules; what a new pour is, NewPourFrom; Auto Generate's order, PourOrder.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
VALUE_DIALOG_TITLE = r'New Clearance Rule'
RULES_FILE = 'polygon_rules.kicad_dru'
BOARD_FILE = 'polygon_rules.kicad_pcb'
# the Move Up and Move Down buttons, from the dialog's top left
MOVE_UP = ( 46, 854 )
MOVE_DOWN = ( 75, 854 )
# an empty part of the pour list, where the pointer rests after a button so that no button shows its tooltip
LIST_EMPTY = ( 400, 500 )


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = 'polygon_rules.kicad_pcb' )

    rules_path = os.path.join( session.project_directory, RULES_FILE )

    with open( rules_path, 'rb' ) as handle:
        rules_before = handle.read()

    board_path = os.path.join( session.project_directory, BOARD_FILE )

    with open( board_path, 'rb' ) as handle:
        board_before = handle.read()

    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    window = session.window_geometry( dialog )
    session.check_picture( 'manager', window )
    shown = session.capture( 'manager_state', window )

    # The list shows the pours of every layer (the Layer filter says All Layers), each layer's together. Move Down puts
    # the selected pour, GND Top, below GND Corner, the next pour on F.Cu (never GND Bottom, on B.Cu); Move Up puts it
    # back
    session.click( window[ 0 ] + MOVE_DOWN[ 0 ], window[ 1 ] + MOVE_DOWN[ 1 ] )
    session.move( window[ 0 ] + LIST_EMPTY[ 0 ], window[ 1 ] + LIST_EMPTY[ 1 ] )
    session.wait_idle( None )
    moved = session.capture( 'moved_down_state', window )
    session.check_picture( 'moved_down', window )
    session.click( window[ 0 ] + MOVE_UP[ 0 ], window[ 1 ] + MOVE_UP[ 1 ] )
    session.move( window[ 0 ] + LIST_EMPTY[ 0 ], window[ 1 ] + LIST_EMPTY[ 1 ] )
    session.wait_idle( None )
    back = session.capture( 'moved_up_state', window )
    session.check( session.pictures_differ( shown, moved ), 'Move Down changes the order' )
    session.check( not session.pictures_differ( shown, back ), 'Move Up puts the pour back' )

    # New Clearance Rule... (Alt+L), For the Selected Polygon (S): the list opens with its first pour selected
    session.key( 'alt+l', window = dialog )
    session.wait_idle( None )
    session.key( 's', refocus = False )
    value_dialog = harness.wait_for( lambda: session.find_window( VALUE_DIALOG_TITLE ), 20,
                                     'the New Clearance Rule value dialog' )
    session.wait_idle( None )
    session.check_picture( 'clearance', session.window_geometry( value_dialog ) )

    # Cancel the value, then the manager: no rule is made and the rules file is as it was
    session.key( 'Escape', window = value_dialog )
    harness.wait_for( lambda: session.find_window( VALUE_DIALOG_TITLE ) is None, 20,
                      'the value dialog to close' )

    # Auto Generate (Alt+G): GND Corner, the smallest, goes ahead of GND Top on F.Cu; GND Bottom is alone on B.Cu
    session.key( 'alt+g', window = dialog )
    session.wait_idle( None )
    session.check_picture( 'auto_generate', window )

    # New Polygon From... (Alt+W), Board Outline (B): a fourth pour, Polygon, following the board, selected in the list
    session.key( 'alt+w', window = dialog )
    session.wait_idle( None )
    session.key( 'b', refocus = False )
    session.wait_idle( None )
    session.check_picture( 'new_pour', window )

    # Cancel the manager: neither the rules file nor the board file has been written
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close' )

    with open( rules_path, 'rb' ) as handle:
        session.check( handle.read() == rules_before, 'cancelling changed ' + RULES_FILE )

    with open( board_path, 'rb' ) as handle:
        session.check( handle.read() == board_before, 'cancelling changed ' + BOARD_FILE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_rules', demo = 'polygon_rules' ) )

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
Board Setup's "Import Settings from Another Board" deletes no copper layer unless the answer is Yes (#1179).  The board
open has eight copper layers and the board imported from has two.  At "Inner Layers to Be Deleted", --scenario escape
presses Escape and --scenario no answers No; Board Setup is closed with OK and the board saved with its eight layers.
"""

import os
import shutil
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_FILE = 'RoyalBlue54L-Feather.kicad_pcb'
BOARD_SETUP_TITLE = r'^Board Setup$'
IMPORT_TITLE = r'^Import Settings$'
QUESTION_TITLE = r'^Inner Layers to Be Deleted$'

# Board Setup's "Import Settings from Another Board..." and OK, from its top left corner
IMPORT_BUTTON = ( 146, 620 )
OK = ( -60, -22 )

# The import dialog, from its top left corner: "Board layers and physical stackup" and "Import Settings"
LAYERS_CHECK_BOX = ( 26, 89 )
IMPORT_SETTINGS = ( 350, 357 )


def case( session, arguments ):
    session.launch( 'pcb', project_file = BOARD_FILE )
    session.wait_idle()
    board = os.path.join( session.project_directory, BOARD_FILE )

    other = os.path.join( session.work_dir, 'other' )
    os.mkdir( other )

    for name in ( 'pic_programmer.kicad_pcb', 'pic_programmer.kicad_pro' ):
        shutil.copy( os.path.join( session.source_dir, 'demos', 'pic_programmer', name ), other )

    session.key( 'c', 'o' )
    setup = session.wait_for_window( BOARD_SETUP_TITLE )
    session.wait_idle()
    left, top, width, height = session.window_geometry( setup )
    session.click( left + IMPORT_BUTTON[ 0 ], top + IMPORT_BUTTON[ 1 ] )

    dialog = session.wait_for_window( IMPORT_TITLE )
    session.wait_idle()
    dialog_left, dialog_top = session.window_geometry( dialog )[ :2 ]
    session._run( [ 'xdotool', 'type', '--delay', '5', os.path.join( other, 'pic_programmer.kicad_pcb' ) ] )
    session.wait_idle()
    session.click( dialog_left + LAYERS_CHECK_BOX[ 0 ], dialog_top + LAYERS_CHECK_BOX[ 1 ] )
    session.wait_idle()
    session.click( dialog_left + IMPORT_SETTINGS[ 0 ], dialog_top + IMPORT_SETTINGS[ 1 ] )

    question = session.wait_for_window( QUESTION_TITLE )
    session.wait_idle()
    session.key( 'Escape' if arguments.scenario == 'escape' else 'alt+n', window = question )
    harness.wait_for( lambda: not session.search_windows( QUESTION_TITLE ), 15, 'the question to close' )
    session.wait_idle()

    session.click( left + width + OK[ 0 ], top + height + OK[ 1 ] )
    # With the layers imported, OK goes on to ask about deleting what is on them
    harness.wait_for( lambda: not session.search_windows( BOARD_SETUP_TITLE ) or session.find_window( r'^Warning$' ), 30,
                      'Board Setup to close' )
    session.check( not session.find_window( r'^Warning$' ),
                   'OK warns that items are on layers removed: the refused import removed the inner copper layers' )
    session.wait_idle()

    replaced = os.stat( board ).st_mtime_ns
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.stat( board ).st_mtime_ns != replaced, 60, 'the board to be saved' )
    session.wait_no_title( r'^\*', 30 )

    with open( board, 'r' ) as handle:
        text = handle.read()

    missing = [ 'In%d.Cu' % layer for layer in range( 1, 7 ) if '"In%d.Cu" signal' % layer not in text ]
    session.check( not missing, 'the board lost the copper layers %s' % ', '.join( missing ) )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = ( 'escape', 'no' ), default = 'escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'import_fewer_layers', add_arguments, demo = 'royalblue54L_feather' ) )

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
Edits to a board and a sheet (#1193): a board with locked items appends; Delete while pasted items are still on the
pointer cancels the paste, leaving nothing to undo; and a tuning pattern deleted with its tracks comes back with them.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The board's one line on the screen, zoomed to fit
BOARD_LINE = ( 400, 409 )

# R1 on the sheet zoomed to fit, as the corners of a box dragged round it
SYMBOL_R1 = ( 570, 455, 670, 520 )

# The "Open" button of the file dialog
OPEN = ( 1298, 889 )

# "Tracks & vias" and "OK" of the Global Deletions dialog
DELETE_TRACKS = ( 664, 480 )
DELETE_OK = ( 907, 679 )


def send( session, *arguments ):
    """
    Send input without waiting for the editor to settle, which it does not while items are on the pointer, then give it
    time to take it.
    """
    session._run( ['xdotool'] + list( arguments ) )
    time.sleep( 2 * harness.TIME_SCALE )


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    session.wait_idle()

    with open( session.project_path, 'r' ) as handle:
        return handle.read()


def append_locked( session ):
    session.key( 'F7' )
    session.wait_for_window( r'Open Board File', 60 )
    session.wait_idle()
    session._run( ['xdotool', 'type', '--delay', '20',
                   os.path.join( session.project_directory, 'other.kicad_pcb' )] )
    session.wait_idle()
    send( session, 'mousemove', str( OPEN[0] ), str( OPEN[1] ), 'click', '1' )
    send( session, 'mousemove', '500', '500', 'click', '1' )
    text = save( session )
    session.check( len( re.findall( r'\(gr_line', text ) ) == 2 and '(locked yes)' in text,
                   'the board with a locked item was not appended' )


def tuning_delete_undo( session ):
    original = save( session )
    session.check( '(generated' in original, 'the board has no tuning pattern to delete' )
    session.key( 'F6' )
    session.wait_idle()
    session.click( *DELETE_TRACKS )
    session.wait_idle()
    session.click( *DELETE_OK )
    session.wait_idle()
    deleted = save( session )
    session.check( '(generated' not in deleted and '(segment' not in deleted,
                   'Global Deletions left the tuning pattern or its tracks' )
    session.key( 'ctrl+z' )
    session.wait_idle()
    session.check( save( session ) == original, 'Undo did not give back the file as it was' )
    session.key( 'ctrl+y' )
    session.wait_idle()
    session.check( save( session ) == deleted, 'Redo did not delete the pattern and its tracks again' )


def paste_then_delete( session, select, pattern ):
    before = len( re.findall( pattern, save( session ) ) )
    select()
    session.wait_idle()
    session.key( 'ctrl+c' )
    session.wait_idle()
    send( session, 'key', 'ctrl+v' )
    send( session, 'key', 'Delete' )
    session.wait_idle()
    session.check( not session.window_title().startswith( '*' ), 'the cancelled paste changed the file' )
    session.key( 'ctrl+z' )
    session.wait_idle()
    after = len( re.findall( pattern, save( session ) ) )
    session.check( before > 0 and after == before,
                   'Delete during the paste left %d items where there were %d' % ( after, before ) )


def paste_then_delete_pcb( session ):
    paste_then_delete( session, lambda: session.click( *BOARD_LINE ), r'\(gr_line' )


def paste_then_delete_sch( session ):
    paste_then_delete( session, lambda: session.drag( *SYMBOL_R1 ), r'\(lib_id "T:R"\)' )


SCENARIOS = {
    'append_locked': ( append_locked, 'pcb', 'board_edits', 'board_edits.kicad_pcb' ),
    'paste_then_delete_pcb': ( paste_then_delete_pcb, 'pcb', 'board_edits', 'board_edits.kicad_pcb' ),
    'paste_then_delete_sch': ( paste_then_delete_sch, 'sch', 'sch_edits', 'sch_edits.kicad_sch' ),
    'tuning_delete_undo': ( tuning_delete_undo, 'pcb', 'board_tuning', 'board_tuning.kicad_pcb' ),
}


def extra_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    scenario, editor, project, name = SCENARIOS[arguments.scenario]
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'pcb.EditorControl.appendBoard\tF7\npcb.GlobalEdit.globalDeletions\tF6\n' )

    session.start_editor( editor, is_infobar_shown = False, project_file = name )
    scenario( session )


if __name__ == '__main__':
    demo = next( ( SCENARIOS[argument][2] for argument in sys.argv if argument in SCENARIOS ), 'board_edits' )
    sys.exit( harness.run_case( case, 'board_edits', extra_arguments, demo = demo ) )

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
A point drag holds an uncommitted change (#1173).  Canceling the drag of a table cell, whose table the revert restores
and whose cell it therefore deletes, must not crash; and a command pressed during a drag of a polygon's corner (add a
corner, delete) must be refused, so that one undo brings the polygon back and a second one finds nothing to do.

A loaded machine can leave keys and moves waiting in the editor, and a button released by then ends the drag before they
are handled.  So each step ends with barrier(), which returns only once the editor has handled all that was sent before
it.

The editor runs with glibc filling freed memory, so that a use of a deleted item does not pass by luck.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# For each editor: a point inside the lower right table cell and its lower handle, a point on the polygon's upper edge
# and its upper right corner, the file's extension and the block of the file that holds the polygon
EDITORS = {
    'pcb': ( ( 500, 420 ), ( 527, 457 ), ( 400, 563 ), ( 527, 563 ), 'kicad_pcb', r'\(gr_poly.*?\(stroke' ),
    'sch': ( ( 560, 390 ), ( 554, 407 ), ( 750, 490 ), ( 846, 490 ), 'kicad_sch', r'\(polyline.*?\(stroke' ),
}


def polygon( session, pattern ):
    """The corners of the polygon in the file as ( x, y ) strings, or None when the file has none."""
    with open( session.project_path, 'r' ) as handle:
        match = re.search( pattern, handle.read(), re.DOTALL )

    return re.findall( r'\(xy ([^)]*)\)', match.group( 0 ) ) if match else None


def save( session ):
    before = os.stat( session.project_path ).st_mtime_ns
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.stat( session.project_path ).st_mtime_ns != before, 30, 'the file to be saved' )
    session.wait_idle()


def press_key( session, key ):
    """
    Press a key without session.key(): its --clearmodifiers also releases a held mouse button and presses it again,
    which ends the drag the key is meant to arrive during.
    """
    session._run( [ 'xdotool', 'key', key ] )


def barrier( session ):
    """
    Toggle the units and wait until the status bar shows the new ones.  The editor handles its input in order, so
    everything sent before has then been handled.  The command leaves the document alone and runs during a drag.
    """
    units = session.region( 'pcb_units' )
    before = session.capture( 'units', units )
    press_key( session, 'q' )
    session.wait_for_change( units, before, timeout = 60 )


def button( session, action ):
    session._run( [ 'xdotool', action, '1' ] )


def press_and_move( session, start, end ):
    """Press the left button at start and drag to end, leaving the button down."""
    session.move( *start )
    barrier( session )
    button( session, 'mousedown' )
    barrier( session )

    for step in range( 1, 4 ):
        session.move( start[0] + ( end[0] - start[0] ) * step // 3, start[1] + ( end[1] - start[1] ) * step // 3 )
        barrier( session )


def release( session ):
    button( session, 'mouseup' )
    barrier( session )
    session.wait_idle()
    session.check( session.editor.poll() is None, 'the editor ended with %s' % session.editor.poll() )


def cancel_table_cell( session, editor ):
    cell, handle = EDITORS[editor][:2]
    session.click( *cell )
    barrier( session )
    press_and_move( session, handle, ( handle[0], handle[1] + 50 ) )
    press_key( session, 'Escape' )
    barrier( session )
    release( session )
    # A move after the revert, so that whatever still holds a pointer to the old cell uses it
    session.move( handle[0] + 60, handle[1] + 60 )
    barrier( session )
    session.check( session.editor.poll() is None, 'the editor ended with %s' % session.editor.poll() )
    session.check( not session.window_title().startswith( '*' ), 'the canceled drag left the file modified' )


def command_during_drag( session, editor, key ):
    edge, corner = EDITORS[editor][2:4]
    pattern = EDITORS[editor][5]
    original = polygon( session, pattern )
    session.click( *edge )
    barrier( session )
    press_and_move( session, corner, ( corner[0] + 30, corner[1] - 20 ) )
    press_key( session, key )
    barrier( session )
    session.move( corner[0] + 50, corner[1] - 30 )
    barrier( session )
    release( session )
    save( session )
    dragged = polygon( session, pattern )
    session.check( dragged is not None, '%s during the drag deleted the polygon' % key )
    session.check( dragged != original, 'the drag did not move the corner' )
    session.check( len( dragged ) == len( original ),
                   '%s during the drag changed the number of corners: %s' % ( key, dragged ) )
    session.key( 'ctrl+z' )
    barrier( session )
    save( session )
    session.check( polygon( session, pattern ) == original, 'one undo did not restore the polygon' )
    session.key( 'ctrl+z' )
    barrier( session )
    session.key( 'ctrl+s' )
    barrier( session )
    session.check( polygon( session, pattern ) == original,
                   'a second undo found another step: %s' % polygon( session, pattern ) )


SCENARIOS = {
    'table_cancel': cancel_table_cell,
    'add_corner': lambda session, editor: command_during_drag( session, editor, 'F9' ),
    'delete': lambda session, editor: command_during_drag( session, editor, 'Delete' ),
}


def extra_arguments( parser ):
    parser.add_argument( '--editor', choices = sorted( EDITORS ), required = True )
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'pcb.PointEditor.addCorner\tF9\nsch.PointEditor.addCorner\tF9\n' )

    # Freed memory is filled with a pattern, so that a use of a deleted item fails instead of passing by luck
    session.env['MALLOC_PERTURB_'] = '165'
    editor = arguments.editor
    session.start_editor( editor, project_file = 'point_drag.' + EDITORS[editor][4],
                          is_infobar_shown = editor == 'pcb' )
    SCENARIOS[arguments.scenario]( session, editor )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'point_drag', extra_arguments, demo = 'point_drag' ) )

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
A new top-level sheet takes no file name that is in use (#1144): the schematic hierarchy's New Top-Level Sheet names the
file after the sheet, and refuses a name whose file exists or belongs to a sheet that is not saved yet.

--scenario subsheet: the name of the demo's subsheet. After Ctrl+S that sheet's file still holds its symbols.
--scenario file: the name of a file on disk that no sheet uses. After Ctrl+S it holds what it held.
--scenario unsaved: the name of a sheet made a moment ago and not saved yet.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Empty space in the Schematic Hierarchy pane, and New Top-Level Sheet in the menu that a right click there opens
HIERARCHY_SPACE = ( 100, 400 )
NEW_TOP_LEVEL_SHEET = ( 199, 500 )

SHEET_NAMES = { 'subsheet': 'pic sockets', 'file': 'kept', 'unsaved': 'draft' }
KEPT = b'kept\n'


def read_bytes( path ):
    with open( path, 'rb' ) as handle:
        return handle.read()


def add_sheet( session, name ):
    session.open_menu( *HIERARCHY_SPACE, button = 3 )
    session.wait_idle()
    session.click( *NEW_TOP_LEVEL_SHEET )
    dialog = session.wait_for_window( r'^New Top-Level Sheet$', 30 )
    session.wait_idle()
    session.key( 'ctrl+a', window = dialog, refocus = False )
    session._run( [ 'xdotool', 'type', '--delay', '10', name ] )
    session.key( 'Return', refocus = False )
    harness.wait_for( lambda: session.find_window( r'^New Top-Level Sheet$' ) is None, 15, 'the name to be taken' )
    session.wait_idle()


def save( session, written ):
    session.raise_window( session.window_id )
    session.key( 'ctrl+s' )
    harness.wait_for( written, 30, 'Ctrl+S to write' )
    session.wait_idle()


def case( session, arguments ):
    scenario = arguments.scenario
    name = SHEET_NAMES[scenario]
    session.start_editor( 'sch' )

    project = session.project_directory
    root = os.path.join( project, 'pic_programmer.kicad_sch' )
    path = os.path.join( project, name.replace( ' ', '_' ) + '.kicad_sch' )

    if scenario == 'file':
        with open( path, 'wb' ) as handle:
            handle.write( KEPT )
    elif scenario == 'unsaved':
        add_sheet( session, name )
        session.check( session.find_window( r'^Error$' ) is None, 'the first sheet of the name was refused' )

    root_before = read_bytes( root )

    add_sheet( session, name )
    refusal = session.find_window( r'^Error$' )

    if refusal is not None:
        session.key( 'Return', window = refusal )
        harness.wait_for( lambda: session.find_window( r'^Error$' ) is None, 15, 'the refusal to close' )
        session.wait_idle()

    if scenario != 'unsaved':
        # The demo is in an older format, so Ctrl+S writes every sheet
        save( session, lambda: read_bytes( root ) != root_before )

    if scenario == 'subsheet':
        symbols = read_bytes( path ).count( b'(lib_id ' )
        session.check( symbols > 0, "the subsheet's file has %d symbols left (%d bytes)"
                       % ( symbols, len( read_bytes( path ) ) ) )
    elif scenario == 'file':
        session.check( read_bytes( path ) == KEPT, 'the file on disk was replaced: it has %d bytes, not %d'
                       % ( len( read_bytes( path ) ), len( KEPT ) ) )

    session.check( refusal is not None, 'the name was taken without a word' )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = tuple( SHEET_NAMES ), default = 'subsheet' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'new_top_level_sheet', add_arguments ) )

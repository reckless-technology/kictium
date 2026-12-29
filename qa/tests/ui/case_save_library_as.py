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
The symbol editor's Save Library As (#1143): it asks where to save, writes the library there, and leaves the original
library as it was, byte for byte. The library of U2A (pic_programmer, a project library) is saved under a new name.

--scenario copy: "Do not update library tables" (the dialog's first choice). Neither table changes.
--scenario folder: the library is made a folder library (one file per symbol) first, and the folder dialog is used.
--scenario add-project: "Add new project library table entry". The project table gets one row for the new file, of
type KiCad, under a nickname no row has yet: a row whose library is missing already holds the file's own name.
--scenario update-row: "Update existing library table entry", with a global row of the same nickname as the project's.
The project's row, which is the one in use, points at the new file afterwards, and the global row is as it was.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import open_symbol_editor

LIBRARY = 'pic_programmer'
DIALOG_TITLE = r'^Save Library .* As\.\.\.'

# The dialog's choices of what to do with the library tables, from its window's top left corner
TABLE_CHOICES = { 'add-project': ( 740, 752 ), 'update-row': ( 236, 752 ) }

# A global row under the project library's nickname, which the project's own row shadows
GLOBAL_ROW = ( LIBRARY, 'KiCad', '${KIPRJMOD}/pic_programmer.kicad_sym' )

# The row that already holds the new file's name, for a library that is not there
MISSING_ROW = ( 'copied', 'KiCad', '${KIPRJMOD}/missing.kicad_sym' )


def read_bytes( path ):
    with open( path, 'rb' ) as handle:
        return handle.read()


def folder_contents( directory ):
    return { name: read_bytes( os.path.join( directory, name ) ) for name in sorted( os.listdir( directory ) ) }


def library_rows( table_path ):
    """( nickname, type, uri ) of every row of a library table, in order."""
    if not os.path.exists( table_path ):
        return []

    with open( table_path, encoding = 'utf-8' ) as handle:
        text = handle.read()

    return re.findall( r'\(lib\s*\(name\s*"([^"]*)"\)\s*\(type\s*"([^"]*)"\)\s*\(uri\s*"([^"]*)"\)', text )


def top_level_lists( text ):
    """The lists directly inside the outermost one, each as its own text."""
    found = []
    depth = 0
    start = 0
    is_in_string = False
    is_escaped = False

    for index, character in enumerate( text ):
        if is_in_string:
            if is_escaped:
                is_escaped = False
            elif character == '\\':
                is_escaped = True
            elif character == '"':
                is_in_string = False
        elif character == '"':
            is_in_string = True
        elif character == '(':
            depth += 1

            if depth == 2:
                start = index
        elif character == ')':
            if depth == 2:
                found.append( text[start:index + 1] )

            depth -= 1

    return found


def add_row( table_path, row ):
    """Append a row to a library table."""
    with open( table_path, encoding = 'utf-8' ) as handle:
        text = handle.read().rstrip()

    with open( table_path, 'w', encoding = 'utf-8' ) as handle:
        handle.write( '%s\n  (lib (name "%s")(type "%s")(uri "%s")(options "")(descr ""))\n)\n' % ( ( text[:-1], ) + row ) )


def make_folder_library( project_directory ):
    """Turn the project's library into a folder library with one file per symbol, and point its table row at it."""
    packed = os.path.join( project_directory, LIBRARY + '.kicad_sym' )
    folder = os.path.join( project_directory, LIBRARY + '.kicad_symdir' )

    with open( packed, encoding = 'utf-8' ) as handle:
        lists = top_level_lists( handle.read() )

    header = [ item for item in lists if not item.startswith( '(symbol' ) ]
    os.mkdir( folder )

    for item in lists:
        if item.startswith( '(symbol' ):
            name = re.match( r'\(symbol\s+"([^"]*)"', item ).group( 1 )

            with open( os.path.join( folder, name.replace( '/', '_' ) + '.kicad_sym' ), 'w', encoding = 'utf-8' ) as out:
                out.write( '(kicad_symbol_lib %s %s)\n' % ( ' '.join( header ), item ) )

    os.remove( packed )
    table = os.path.join( project_directory, 'sym-lib-table' )

    with open( table, encoding = 'utf-8' ) as handle:
        text = handle.read()

    with open( table, 'w', encoding = 'utf-8' ) as handle:
        handle.write( text.replace( LIBRARY + '.kicad_sym"', LIBRARY + '.kicad_symdir"' ) )


def byte_count( contents ):
    """The bytes in a library's contents: one file's, or those of every file of a folder."""
    return sum( len( data ) for data in contents.values() ) if isinstance( contents, dict ) else len( contents )


def ask_save_library_as( session, original_is_unchanged, describe ):
    """Press the key of Save Library As and return the dialog it opens."""
    session.wait_idle()
    session.key( 'ctrl+shift+s' )

    def dialog_or_write():
        return session.find_window( DIALOG_TITLE ) or not original_is_unchanged()

    harness.wait_for( dialog_or_write, 30, 'Save Library As to ask for a place' )
    session.check( original_is_unchanged(), 'Save Library As wrote over the original library' + describe() )
    window = session.wait_for_window( DIALOG_TITLE, 10 )
    session.wait_idle()
    return window


def case( session, arguments ):
    scenario = arguments.scenario
    is_folder = scenario == 'folder'
    copy_demo = session.copy_demo

    def prepare_demo():
        directory = copy_demo()

        if is_folder:
            make_folder_library( directory )
        elif scenario == 'add-project':
            add_row( os.path.join( directory, 'sym-lib-table' ), MISSING_ROW )
        elif scenario == 'update-row':
            add_row( os.path.join( session.env['KICAD_CONFIG_HOME'], session._version_directory(), 'sym-lib-table' ),
                     GLOBAL_ROW )

        return directory

    session.copy_demo = prepare_demo

    open_symbol_editor( session )

    project = session.project_directory
    project_table = os.path.join( project, 'sym-lib-table' )
    global_table = os.path.join( session.env['KICAD_CONFIG_HOME'], session._version_directory(), 'sym-lib-table' )
    original = os.path.join( project, LIBRARY + ( '.kicad_symdir' if is_folder else '.kicad_sym' ) )
    contents = folder_contents if is_folder else read_bytes
    original_contents = contents( original )
    original_rows = ( library_rows( project_table ), library_rows( global_table ) )

    def original_is_unchanged():
        return contents( original ) == original_contents

    def describe():
        return ' (%d bytes before, %d after)' % ( byte_count( original_contents ), byte_count( contents( original ) ) )

    window = ask_save_library_as( session, original_is_unchanged, describe )

    if is_folder:
        target = os.path.join( project, 'copied.kicad_symdir' )
        os.mkdir( target )
        # A slash opens the folder chooser's location entry
        session.key( 'slash', window = window, refocus = False )
        session._run( [ 'xdotool', 'type', '--delay', '10', target[1:] ] )
        session.key( 'Return', refocus = False )
        harness.wait_for( lambda: len( os.listdir( target ) ) == len( original_contents ), 30,
                          'the new folder library to be written' )
    else:
        target = os.path.join( project, 'copied.kicad_sym' )

        if scenario in TABLE_CHOICES:
            left, top = session.window_geometry( window )[:2]
            session.click( left + TABLE_CHOICES[scenario][0], top + TABLE_CHOICES[scenario][1] )
            session.wait_idle()
            # The click took the focus from the name, which Alt+N does not reach, so the name is clicked
            session.click( left + 300, top + 27 )

        session.key( 'ctrl+a', window = window, refocus = False )
        session._run( [ 'xdotool', 'type', '--delay', '10', target ] )
        session.key( 'Return', refocus = False )
        harness.wait_for( lambda: os.path.exists( target ), 30, 'the new library file to be written' )

    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 15, 'the file dialog to close' )
    session.wait_idle()

    session.check( original_is_unchanged(), 'Save Library As wrote over the original library' + describe() )

    expected_project_rows, expected_global_rows = original_rows

    if scenario == 'add-project':
        expected_project_rows = expected_project_rows + [ ( 'copied1', 'KiCad', '${KIPRJMOD}/copied.kicad_sym' ) ]

        # The row is written after the library, once the dialog has closed
        harness.wait_for( lambda: library_rows( project_table ) != original_rows[0], 15, 'the new table row' )
        session.wait_idle()
    elif scenario == 'update-row':
        expected_project_rows = [ ( LIBRARY, 'KiCad', '${KIPRJMOD}/copied.kicad_sym' ) ]

        harness.wait_for( lambda: ( library_rows( project_table ), library_rows( global_table ) ) != original_rows, 15,
                          'a table row to change' )
        session.wait_idle()

    project_rows = library_rows( project_table )
    global_rows = library_rows( global_table )
    session.check( ( project_rows, global_rows ) == ( expected_project_rows, expected_global_rows ),
                   'the library tables are project %r, global %r, not project %r, global %r'
                   % ( project_rows, global_rows, expected_project_rows, expected_global_rows ) )
    session.check( session.find_window( r'Error' ) is None, 'an error box is up' )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = ( 'copy', 'folder', 'add-project', 'update-row' ), default = 'copy' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'save_library_as', add_arguments ) )

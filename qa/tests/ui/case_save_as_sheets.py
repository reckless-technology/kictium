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
The schematic editor's Save As replaces no file without asking, and a Save As that stops changes nothing (#1144). The
demo has a root sheet and one subsheet, pic_sockets, and Save As copies it beside the new root by default.

--scenario replace: the folder saved to has a pic_sockets sheet of another design. A warning comes up first; on
refusing it that file is as it was, nothing is written there, and the next Ctrl+S writes the schematic's own files.
--scenario locked: the file named is read-only, so the save is refused. The next Ctrl+S writes the schematic's own
files, not the ones in the folder that was refused.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SHEETS = ( 'pic_programmer.kicad_sch', 'pic_sockets.kicad_sch' )
OTHER_DESIGN = b'another design\n'


def read_bytes( path ):
    with open( path, 'rb' ) as handle:
        return handle.read()


def case( session, arguments ):
    scenario = arguments.scenario
    session.start_editor( 'sch' )

    project = session.project_directory
    elsewhere = os.path.join( session.work_dir, 'elsewhere' )
    os.mkdir( elsewhere )
    other_name = 'pic_sockets.kicad_sch' if scenario == 'replace' else 'copy.kicad_sch'
    other = os.path.join( elsewhere, other_name )

    with open( other, 'wb' ) as handle:
        handle.write( OTHER_DESIGN )

    if scenario == 'locked':
        os.chmod( other, 0o444 )

    own_before = [ read_bytes( os.path.join( project, sheet ) ) for sheet in SHEETS ]

    def elsewhere_is_unchanged():
        return os.listdir( elsewhere ) == [ other_name ] and read_bytes( other ) == OTHER_DESIGN

    def own_files_written():
        return all( read_bytes( os.path.join( project, sheet ) ) != before
                    for sheet, before in zip( SHEETS, own_before ) )

    session.key( 'ctrl+shift+s' )
    dialog = session.wait_for_window( r'^Schematic Files$', 30 )
    session.wait_idle()
    session.key( 'ctrl+a', window = dialog, refocus = False )
    session._run( [ 'xdotool', 'type', '--delay', '10', os.path.join( elsewhere, 'copy.kicad_sch' ) ] )
    session.key( 'Return', refocus = False )

    if scenario == 'locked':
        # The file chooser's own question about the file named, then the refusal
        session.wait_idle()
        session.key( 'alt+r', refocus = False )
        warning_title = r'^Locked File Warning$'
    else:
        warning_title = r'^Save Warning$'

    harness.wait_for( lambda: session.find_window( warning_title ) or not elsewhere_is_unchanged(), 30,
                      'Save As to warn' )
    session.check( elsewhere_is_unchanged(), 'Save As wrote in the other folder without asking: %r, %d bytes in %s'
                   % ( sorted( os.listdir( elsewhere ) ), len( read_bytes( other ) ), other_name ) )
    warning = session.wait_for_window( warning_title, 10 )
    session.wait_idle()
    session.key( 'Escape', window = warning )
    harness.wait_for( lambda: session.find_window( warning_title ) is None, 15, 'the warning to close' )
    session.wait_idle()
    session.check( elsewhere_is_unchanged(), 'the refused Save As wrote in the other folder' )

    # The demo is in an older format, so Ctrl+S writes every sheet, to wherever the sheet now says it lives
    session.raise_window( session.window_id )
    session.key( 'ctrl+s' )

    harness.wait_for( lambda: own_files_written() or not elsewhere_is_unchanged()
                      or session.find_window( r'Warning' ), 30, 'Ctrl+S after the refused Save As' )
    session.wait_idle()
    session.check( elsewhere_is_unchanged(), 'Ctrl+S after the refused Save As wrote in the other folder: %r'
                   % sorted( os.listdir( elsewhere ) ) )
    session.check( session.find_window( r'Warning' ) is None, 'Ctrl+S after the refused Save As was refused too' )
    session.check( own_files_written(), "Ctrl+S after the refused Save As did not write the schematic's own files" )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = ( 'replace', 'locked' ), default = 'replace' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'save_as_sheets', add_arguments ) )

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
Back annotation: in the PCB editor, D then U asks first how many differences there are and how many an automatic
change order can resolve, and then opens the Engineering Change Order (Design > Update Schematics) over the schematic
editor. The board's C1 was renamed C29 and given another value. Validate fills the Check column, Execute the Done
column, and the log in the project folder holds a line per change (the designator one in Altium's form); closing the
dialog leaves the schematic modified and unsaved.
"""

import glob
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def change_property( path, reference, name, new_value ):
    """Change a property of the symbol or footprint of a reference in a demo file, so that the documents differ."""
    with open( path, 'r', encoding = 'utf-8' ) as handle:
        text = handle.read()

    anchor = re.search( r'\(property "Reference" "%s"' % re.escape( reference ), text )

    if not anchor:
        raise harness.CaseFailure( 'no %s in %s' % ( reference, path ) )

    pattern = re.compile( r'\(property "%s" "[^"]*"' % re.escape( name ) )
    found = pattern.search( text, anchor.start() )
    text = text[:found.start()] + '(property "%s" "%s"' % ( name, new_value ) + text[found.end():]

    with open( path, 'w', encoding = 'utf-8' ) as handle:
        handle.write( text )


def read_log( session, kind ):
    """The lines of the one change-order log of the project folder, kind being SCH or PCB."""
    logs = glob.glob( os.path.join( session.project_directory, 'pic_programmer %s ECO *.LOG' % kind ) )
    session.check( len( logs ) == 1, 'expected one %s ECO log, found %r' % ( kind, logs ) )

    with open( logs[0], 'r', encoding = 'utf-8' ) as handle:
        return handle.read().splitlines()


def run_dialog( session, dialog, name ):
    """Validate the change order, execute it and capture the dialog after each step."""
    x, y, width, height = session.window_geometry( dialog )
    region = ( x, y, width, height )

    session.check_picture( name + '_open', region )

    session.click( x + 71, y + height - 20 )      # Validate Changes
    session.wait_idle()
    session.check_picture( name + '_validated', region )

    session.click( x + 217, y + height - 20 )     # Execute Changes
    session.wait_idle()
    session.check_picture( name + '_executed', region )

    session.click( x + width - 53, y + height - 20 )   # Close
    session.wait_idle()


def mutate( directory ):
    board = os.path.join( directory, 'pic_programmer.kicad_pcb' )
    change_property( board, 'C1', 'Value', '47uF' )
    change_property( board, 'C1', 'Reference', 'C29' )


def case( session, arguments ):
    session.launch_in_manager( 'pcbnew', mutate )
    board = session.window_id

    session.click( 800, 500 )
    session.key( 'd', 'u', window = board )

    question = session.wait_for_window( r'Update Schematics' )
    session.wait_idle()
    x, y, width, height = session.window_geometry( question )
    session.check_picture( 'back_question', ( x, y, width, height ) )
    session.key( 'Return', window = question )

    dialog = session.wait_for_window( r'Engineering Change Order' )
    session.wait_idle()
    run_dialog( session, dialog, 'back' )

    schematic = session.find_window( r'Schematic Editor' )
    session.check( schematic is not None, 'the schematic editor is not up after the back annotation' )
    session.wait_title( r'^\*', window = schematic )

    lines = read_log( session, 'SCH' )
    session.check( 'Change Component Designator: OldDesignator=C1 NewDesignator=C29' in lines,
                   'the log does not hold the designator change C1 to C29: %r' % lines )
    session.check( any( line.startswith( 'Change Component Value: ' ) for line in lines ),
                   'the log does not hold the value change: %r' % lines )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'change_order_back' ) )

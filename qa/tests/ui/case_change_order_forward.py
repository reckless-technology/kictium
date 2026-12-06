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
Forward annotation: in the schematic editor, D then U opens the Engineering Change Order (Design > Update PCB
Document) over the PCB editor. The schematic's C1 was given another value, so the order holds a value change beside
the demo's own differences. Validate fills the Check column, Execute the Done column, and the log in the project folder
holds a line per change; closing the dialog leaves the PCB modified and unsaved.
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


def case( session, arguments ):
    session.launch_in_manager( 'eeschema',
                               lambda directory: change_property( os.path.join( directory, 'pic_programmer.kicad_sch' ),
                                                                  'C1', 'Value', '47uF' ) )
    schematic = session.window_id

    session.click( 800, 500 )
    session.key( 'd', 'u', window = schematic )

    dialog = session.wait_for_window( r'Engineering Change Order' )
    session.wait_idle()
    run_dialog( session, dialog, 'forward' )

    pcb = session.find_window( r'PCB Editor' )
    session.check( pcb is not None, 'the PCB editor is not up after the forward annotation' )
    session.wait_title( r'^\*', window = pcb )

    lines = read_log( session, 'PCB' )
    session.check( 'Change Component Value: Designator=C1 OldValue=100\u00b5F NewValue=47uF' in lines,
                   'the log does not hold the value change of C1: %r' % lines )
    session.check( all( re.match( r'^(Change|Add|Remove) [A-Za-z ]+: ', line ) for line in lines ),
                   'a log line is not in the form of a change: %r' % lines )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'change_order_forward' ) )

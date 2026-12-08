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
Positional Re-Annotate: in the PCB editor under the Altium-style profile a fast T then N (Tools > Re-Annotate) opens the
dialog, which is captured, and Esc closes it again. A second T N and Enter run it with its defaults: the board is
modified and a record file named like Altium's (`<board> MM-DD-YYYY HH-MM-SS AM.WAS`) appears beside the board.

The dialog is a window of its own, found as a new top-level window by its title, which carries the units in brackets.
The capture is taken from the screen, so the pictures of the five processing orders are in it.
"""

import glob
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Positional Re-Annotate \('


def case( session, arguments ):
    session.start_editor( 'pcb' )

    session.key( 't', 'n' )
    dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Positional Re-Annotate dialog' )
    window = dialog[0]
    session.check( session.window_title( window ).startswith( 'Positional Re-Annotate (' ),
                   'the dialog title is %r' % session.window_title( window ) )

    # a moment for the pictures and the layout to settle, then the dialog on its own
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == window ][0]
    session.check_picture( 'dialog', geometry[2:6] )

    session.key( 'Escape', window = window )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )
    session.check( not glob.glob( os.path.join( session.project_directory, '*.WAS' ) ), 'Esc wrote a record' )
    session.check( '*' not in session.window_title(), 'Esc modified the board' )

    # Run it with the defaults: one message window follows, and Enter dismisses it
    before = { entry[0] for entry in session.mapped_windows() }
    session.key( 't', 'n' )
    harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the dialog again' )
    session.key( 'Return' )

    # the message about the run is shown while the dialog is still open, and the dialog closes when it is dismissed
    def message_windows():
        return [ entry for entry in session.mapped_windows()
                 if entry[0] not in before and entry[4] > 100 and entry[5] > 50
                 and not re.match( DIALOG_TITLE, entry[1] ) ]

    message = harness.wait_for( message_windows, 15, 'the message about the run' )
    # the file name in the message carries the time of the run
    session.check_picture( 'message', message[0][2:6], masks = [ ( 130, 40, 433, 40 ) ] )
    session.key( 'Return', window = message[0][0] )
    harness.wait_for( lambda: not message_windows(), 10, 'the message to close' )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )

    session.wait_title( r'\*' )
    records = glob.glob( os.path.join( session.project_directory, '*.WAS' ) )
    session.check( len( records ) == 1, 'expected one record file, found %r' % records )
    session.check( re.fullmatch( r'pic_programmer \d\d-\d\d-\d{4} \d\d-\d\d-\d\d (AM|PM)\.WAS',
                                 os.path.basename( records[0] ) ), 'record name %r' % records[0] )

    with open( records[0], 'rb' ) as handle:
        content = handle.read()

    session.check( content.endswith( b'\r\n' ) and b'\n' not in content.replace( b'\r\n', b'' ), 'not CRLF' )
    session.check( all( re.fullmatch( rb'\S+ \S+', line ) for line in content.split( b'\r\n' )[:-1] ),
                   'a line is not OLD NEW' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'positional_reannotate' ) )

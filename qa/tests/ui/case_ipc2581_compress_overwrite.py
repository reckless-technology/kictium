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
The IPC-2581 export replaces no file without asking when "Compress output" changes its name (#1179).  The file chooser
is answered with out.xml, then "Compress output" is ticked, which makes the name out.zip: there is such a file already.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

OTHER_ARCHIVE = b'another archive\n'
DIALOG_TITLE = r'^Export IPC-2581$'
CHOOSER_TITLE = r'^Export IPC-2581 File$'
QUESTION_TITLE = r'^Confirmation$'

# The File menu, its "Fabrication Outputs" and that menu's "IPC-2581 File..."
FILE_MENU = ( 19, 14 )
FABRICATION_OUTPUTS = ( 94, 368 )
IPC_2581 = ( 366, 422 )

# The export dialog, from its top left corner: the folder button, "Compress output" and Export
BROWSE = ( 706, 27 )
COMPRESS = ( 27, 226 )
EXPORT = ( 668, 561 )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    elsewhere = os.path.join( session.work_dir, 'elsewhere' )
    os.mkdir( elsewhere )
    archive = os.path.join( elsewhere, 'out.zip' )

    with open( archive, 'wb' ) as handle:
        handle.write( OTHER_ARCHIVE )

    def archive_is_unchanged():
        with open( archive, 'rb' ) as handle:
            return handle.read() == OTHER_ARCHIVE

    for point in ( FILE_MENU, FABRICATION_OUTPUTS, IPC_2581 ):
        session.click( *point )
        session.wait_idle()

    dialog = session.wait_for_window( DIALOG_TITLE )
    session.wait_idle()
    left, top = session.window_geometry( dialog )[ :2 ]
    session.click( left + BROWSE[ 0 ], top + BROWSE[ 1 ] )
    chooser = session.wait_for_window( CHOOSER_TITLE, 30 )
    session.wait_idle()
    session.key( 'ctrl+a', window = chooser, refocus = False )
    session._run( [ 'xdotool', 'type', '--delay', '10', os.path.join( elsewhere, 'out.xml' ) ] )
    session.key( 'Return', refocus = False )
    harness.wait_for( lambda: not session.search_windows( CHOOSER_TITLE ), 30, 'the file chooser to close' )
    session.wait_idle()
    session.click( left + COMPRESS[ 0 ], top + COMPRESS[ 1 ] )
    session.wait_idle()
    session.click( left + EXPORT[ 0 ], top + EXPORT[ 1 ] )

    harness.wait_for( lambda: session.find_window( QUESTION_TITLE ) or not archive_is_unchanged(), 60,
                      'the export to ask' )
    session.check( archive_is_unchanged(), 'the export replaced out.zip without asking' )
    question = session.wait_for_window( QUESTION_TITLE, 10 )
    session.wait_idle()
    session.key( 'Escape', window = question )
    harness.wait_for( lambda: session.find_window( QUESTION_TITLE ) is None, 15, 'the question to close' )
    session.wait_idle()
    session.check( archive_is_unchanged(), 'the refused export replaced out.zip' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'ipc2581_compress_overwrite' ) )

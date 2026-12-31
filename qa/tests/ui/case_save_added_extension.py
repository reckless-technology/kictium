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
A Save As whose name gets its extension added after the file chooser replaces no file without asking (#1179).  On GTK the
chooser asks about the name as typed, so a board saved as "existing" replaced existing.kicad_pcb unasked.  Escape at the
question leaves that file as it was.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

OTHER_BOARD = b'another board\n'
QUESTION_TITLE = r'^Confirmation$'


def case( session, arguments ):
    session.start_editor( 'pcb' )

    elsewhere = os.path.join( session.work_dir, 'elsewhere' )
    os.mkdir( elsewhere )
    existing = os.path.join( elsewhere, 'existing.kicad_pcb' )

    with open( existing, 'wb' ) as handle:
        handle.write( OTHER_BOARD )

    def existing_is_unchanged():
        with open( existing, 'rb' ) as handle:
            return handle.read() == OTHER_BOARD

    session.key( 'ctrl+shift+s' )
    dialog = session.wait_for_window( r'^Save Board File As$', 30 )
    session.wait_idle()
    session.key( 'ctrl+a', window = dialog, refocus = False )
    session._run( [ 'xdotool', 'type', '--delay', '10', os.path.join( elsewhere, 'existing' ) ] )
    session.key( 'Return', refocus = False )

    harness.wait_for( lambda: session.find_window( QUESTION_TITLE ) or not existing_is_unchanged(), 30,
                      'Save As to ask' )
    session.check( existing_is_unchanged(), 'Save As replaced existing.kicad_pcb without asking' )
    question = session.wait_for_window( QUESTION_TITLE, 10 )
    session.wait_idle()
    session.key( 'Escape', window = question )
    harness.wait_for( lambda: session.find_window( QUESTION_TITLE ) is None, 15, 'the question to close' )
    session.wait_idle()
    session.check( existing_is_unchanged(), 'the refused Save As replaced existing.kicad_pcb' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'save_added_extension' ) )

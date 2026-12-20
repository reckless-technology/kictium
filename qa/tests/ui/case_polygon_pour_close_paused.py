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
Closing the PCB editor while a pour's placement is paused (#810). Two corners are placed after P G and Tab pauses, so
the Properties panel shows the pour's rows, which hold references into the placing tool. Then the editor's window is
asked to close, as its close button does. The tools shut down first, the placement ends and its rows leave the panel
before the panel goes, so the editor quits on its own with exit code 0. A dialog in the way (a save prompt, a tool
still active) fails the case by its title rather than by a timeout. No picture is a reference.
"""

import os
import signal
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# two corners of a pour on the demo board zoomed to fit, and where the pointer rests clear of them
CORNERS = ( ( 300, 300 ), ( 600, 300 ) )
POINTER = ( 200, 640 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    panel = session.region( 'properties_panel_full' )

    session.move( *POINTER )
    session.wait_idle( panel )
    board_panel = session.capture( 'board_panel', panel )

    # P G, two corners, then Tab: the panel shows the pour being placed
    session.key( 'p', 'g' )
    session.wait_input_handled()

    for corner in CORNERS:
        session.click( *corner )
        session.wait_input_handled()

    session.move( *POINTER )
    session.key( 'Tab' )
    session.wait_idle( panel )
    session.check( session.pictures_differ( board_panel, session.capture( 'paused_panel', panel ) ),
                   'the Properties panel shows the paused pour' )

    # Close the editor: it quits, or a window it opens on the way is named
    windows_before = { entry[0] for entry in session.mapped_windows() }
    session.close_window( session.window_id )

    def quit_or_dialog():
        if session.editor.poll() is not None:
            return 'quit'

        return [ entry for entry in session.mapped_windows() if entry[0] not in windows_before ] or None

    outcome = harness.wait_for( quit_or_dialog, 90, 'the PCB editor to quit, or a dialog to appear' )

    if outcome != 'quit':
        titles = ', '.join( repr( entry[1] ) for entry in outcome )
        raise harness.CaseFailure( 'closing the editor with a paused pour opened ' + titles + ' instead of quitting' )

    code = session.editor.returncode

    if code < 0:
        raise harness.CaseFailure( 'the PCB editor was killed by %s on quitting' % signal.Signals( -code ).name )

    session.check( code == 0, 'the PCB editor quit with exit code %d' % code )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_close_paused' ) )

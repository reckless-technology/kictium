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
The key-sequence popup delay in Preferences (Common > Editing). T then P opens Preferences; a search for "key sequence"
and for "delay" finds the page, and its control shows the stored 300 ms. The delay is set to 1500 ms and OK pressed;
the setting is in the settings file, and without a restart a lone P then shows no popup after the old 300 ms but does
after the new delay. With the control set to 0 the popup is there at once.
"""

import json
import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Preferences$'
# Where things are on the dialog, from its top left corner
SEARCH_BOX = ( 40, 25 )
DELAY_FIELD = ( 866, 297 )
OK_BUTTON = ( 940, 712 )
# The page's Editing group, and the canvas the popup is drawn over
EDITING_REGION = ( 650, 180, 330, 160 )
CANVAS_REGION = ( 40, 120, 1000, 800 )
NEW_DELAY_MS = 1500
# A search that has not shown its result after this many seconds is typed again, up to this many times
SEARCH_APPLY_TIME = 8
SEARCH_ATTEMPTS = 3
# A point on the board, where the popup is drawn
CANVAS_POINT = ( 500, 450 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    def stored_delay():
        return session.read_common_settings()[ 'input' ].get( 'key_sequence_hint_delay_ms' )

    def open_preferences():
        session.key( 't', 'p' )
        dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'Preferences' )[ 0 ]
        session.wait_idle( None )
        x, y, width, height = session.window_geometry( dialog )
        return dialog, x, y, width, height

    def snapshot( name ):
        """The canvas right now, with no wait for the screen to settle (the popup is on a timer)."""
        path = os.path.join( session.work_dir, name + '.png' )

        with open( path, 'wb' ) as handle:
            handle.write( session.grab( CANVAS_REGION ) )

        return path

    def type_text( text ):
        names = { ' ': 'space', '-': 'minus' }
        session.key( *[ names.get( c, c ) for c in text ], refocus = False )

    dialog, x, y, width, height = open_preferences()
    window = ( x, y, width, height )

    def search_for( words, name ):
        """
        Type a search and wait until the dialog shows its result. The dialog reads the settings pages for the search on
        idle events after it opens, and puts the focus back where it was after each page, so on a loaded machine a
        click on the search box can be undone and the typing lost (#397): when the picture still does not match after a
        wait, click, select all and type again (the typing replaces whatever the box holds).
        """
        reference = os.path.join( harness.REFERENCE_DIR, '%s.%s.png' % ( session.case_name, name ) )

        for attempt in range( SEARCH_ATTEMPTS ):
            session.click( x + SEARCH_BOX[ 0 ], y + SEARCH_BOX[ 1 ] )
            session.key( 'ctrl+a', refocus = False )
            type_text( words )
            session.wait_idle( window )

            if session.update_references or not os.path.exists( reference ):
                return

            deadline = time.monotonic() + SEARCH_APPLY_TIME
            capture_name = '%s_attempt%d' % ( name, attempt )

            while time.monotonic() < deadline:
                if session.compare_files( session.capture( capture_name, window ), reference ) == 0:
                    return

                time.sleep( 0.5 )

    # The search finds the page by either word, and the page shows the stored default
    for words, name in ( ( 'key sequence', 'searched_key_sequence' ), ( 'delay', 'searched_delay' ) ):
        search_for( words, name )
        session.check_picture( name, window )

    # Set the delay on the page and close with OK
    session.click( x + DELAY_FIELD[ 0 ], y + DELAY_FIELD[ 1 ] )
    session.key( 'ctrl+a', refocus = False )
    type_text( str( NEW_DELAY_MS ) )
    session.key( 'Tab', refocus = False )
    session.wait_idle( window )
    session.check_picture( 'delay_typed', window )
    session.click( x + OK_BUTTON[ 0 ], y + OK_BUTTON[ 1 ] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'Preferences to close' )
    session.wait_idle( None )

    # In the editor the stored value is the new one; the settings file is written when the editor closes the dialog
    harness.wait_for( lambda: stored_delay() == NEW_DELAY_MS, 15, 'the delay in the settings file' )

    # No restart: P alone shows no popup after the old 300 ms, and the popup is there after the new delay
    session.move( *CANVAS_POINT )
    idle = snapshot( 'before_p' )
    session.key( 'p' )
    time.sleep( 0.8 )
    session.check( not session.pictures_differ( idle, snapshot( 'after_old_delay' ) ),
                   'the popup showed after the old delay of 300 ms, with the delay set to %d' % NEW_DELAY_MS )
    harness.wait_for( lambda: session.pictures_differ( idle, snapshot( 'popup_probe' ) ), 15, 'the popup after the new delay' )
    session.check_picture( 'popup_after_new_delay', CANVAS_REGION )
    session.key( 'Escape' )
    session.wait_idle( CANVAS_REGION )

    # With 0 the popup is at once: a capture straight after the key shows it
    dialog, x, y, width, height = open_preferences()
    session.click( x + DELAY_FIELD[ 0 ], y + DELAY_FIELD[ 1 ] )
    session.key( 'ctrl+a', refocus = False )
    type_text( '0' )
    session.key( 'Tab', refocus = False )
    session.click( x + OK_BUTTON[ 0 ], y + OK_BUTTON[ 1 ] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'Preferences to close' )
    harness.wait_for( lambda: stored_delay() == 0, 15, 'a delay of 0 in the settings file' )
    session.move( *CANVAS_POINT )
    idle = snapshot( 'idle_again' )
    session.key( 'p' )
    harness.wait_for( lambda: session.pictures_differ( idle, snapshot( 'popup_at_once' ) ), 3, 'the popup at once' )
    session.check_picture( 'popup_at_once', CANVAS_REGION )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'key_sequence_delay' ) )

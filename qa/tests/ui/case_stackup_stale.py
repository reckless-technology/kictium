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
The Stackup tab checks the board when it is shown again (#443, piece T3). The tab is not modal, so Board Setup can change
the stackup while it is open.

Edited tab: a dielectric sublayer is added (the tab shows the mark), Board Setup changes the dielectric's thickness, and
returning to the tab asks Keep My Edits or Reload. Keep My Edits keeps the sublayer. After a second change, Reload shows
the board's stackup and takes the mark off. Clean tab: after a third change, returning to the tab asks nothing and shows
the board's stackup. Each state is captured.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_SETUP_TITLE = r'^Board Setup$'
PROMPT_TITLE = r'^Stackup Changed$'

# Board Setup, from its top left corner: the Physical Stackup page, the first dielectric's thickness, and OK
PHYSICAL_STACKUP_PAGE = ( 101, 97 )
THICKNESS_FIELD = ( 710, 284 )
OK = ( -60, -22 )

# The strip, from its left edge: the board's tab and the Stackup tab
STRIP_WIDTH = 700
BOARD_TAB = ( 100, 16 )
STACKUP_TAB = ( 315, 16 )

# The Stackup page, from the panel's top left corner
ADD = ( 51, 63 )
NAME_X = 90
FIRST_DIELECTRIC_Y = 131 + 4 * 31


def case( session, arguments ):
    session.start_editor( 'pcb' )

    content = session.canvas_rectangle()
    strip_height = session.canvas_shift( 'pcb' )
    strip = ( content[ 0 ], content[ 1 ] - strip_height, STRIP_WIDTH, strip_height )

    def on_strip( point ):
        return strip[ 0 ] + point[ 0 ], strip[ 1 ] + point[ 1 ]

    def in_panel( point ):
        return content[ 0 ] + point[ 0 ], content[ 1 ] + point[ 1 ]

    def rest():
        session.move( content[ 0 ] + 300, content[ 1 ] + content[ 3 ] - 20 )
        session.wait_idle( content )

    def change_thickness( value ):
        """Board Setup's Physical Stackup page, the first dielectric's thickness set, and OK."""
        session.key( 'c', 'o' )
        setup = session.wait_for_window( BOARD_SETUP_TITLE )
        session.wait_idle()
        left, top, width, height = session.window_geometry( setup )
        session.click( left + PHYSICAL_STACKUP_PAGE[ 0 ], top + PHYSICAL_STACKUP_PAGE[ 1 ] )
        session.wait_idle( ( left, top, width, height ) )
        session.click( left + THICKNESS_FIELD[ 0 ], top + THICKNESS_FIELD[ 1 ] )
        session.key( 'ctrl+a', window = setup )

        for character in value:
            session.key( { '.': 'period', ' ': 'space' }.get( character, character ), window = setup )

        session.key( 'Tab', window = setup )
        session.click( left + width + OK[ 0 ], top + height + OK[ 1 ] )
        harness.wait_for( lambda: not session.search_windows( BOARD_SETUP_TITLE ), 15, 'Board Setup to close' )
        session.wait_idle()

    # The tab is opened and edited
    session.key( 'd', 'k' )
    session.wait_idle( content )
    session.click( *in_panel( ( NAME_X, FIRST_DIELECTRIC_Y ) ) )
    session.click( *in_panel( ADD ) )
    rest()
    session.check_picture( 'edited', content )

    # Board Setup changes the stackup while the board's tab is shown
    session.click( *on_strip( BOARD_TAB ) )
    session.wait_idle( content )
    change_thickness( '1.2 mm' )

    # Returning to the tab asks, because it has edits
    session.click( *on_strip( STACKUP_TAB ) )
    prompt = session.wait_for_window( PROMPT_TITLE )
    session.wait_idle()
    session.check_picture( 'prompt', session.window_geometry( prompt ) )
    session.key( 'alt+k', window = prompt )
    harness.wait_for( lambda: not session.search_windows( PROMPT_TITLE ), 10, 'the prompt to close' )
    rest()
    session.check_picture( 'kept', content )
    session.check_picture( 'kept_strip', strip )

    # Escape at the question keeps the edits too: it must not take the answer which loses them (#1179)
    session.click( *on_strip( BOARD_TAB ) )
    session.wait_idle( content )
    change_thickness( '1.4 mm' )
    session.click( *on_strip( STACKUP_TAB ) )
    prompt = session.wait_for_window( PROMPT_TITLE )
    session.wait_idle()
    session.key( 'Escape', window = prompt )
    harness.wait_for( lambda: not session.search_windows( PROMPT_TITLE ), 10, 'the prompt to close' )
    rest()
    session.check_picture( 'kept', content )
    session.check_picture( 'kept_strip', strip )

    # A second change, and Reload: the board's stackup is shown and the mark is gone
    session.click( *on_strip( BOARD_TAB ) )
    session.wait_idle( content )
    change_thickness( '1.1 mm' )
    session.click( *on_strip( STACKUP_TAB ) )
    prompt = session.wait_for_window( PROMPT_TITLE )
    session.wait_idle()
    session.key( 'alt+r', window = prompt )
    harness.wait_for( lambda: not session.search_windows( PROMPT_TITLE ), 10, 'the prompt to close' )
    rest()
    session.check_picture( 'reloaded', content )
    session.check_picture( 'reloaded_strip', strip )

    # With no edits, a third change reads in silently
    session.click( *on_strip( BOARD_TAB ) )
    session.wait_idle( content )
    change_thickness( '1.3 mm' )
    session.click( *on_strip( STACKUP_TAB ) )
    session.wait_idle( content )
    session.wait_editor_quiet()
    session.check( not session.search_windows( PROMPT_TITLE ), 'a clean Stackup tab asked about a change of the board' )
    rest()
    session.check_picture( 'clean_reloaded', content )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'stackup_stale' ) )

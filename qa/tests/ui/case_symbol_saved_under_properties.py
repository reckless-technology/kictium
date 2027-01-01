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
Symbol Properties stays open while the Symbol Editor saves the symbol it was opened on (#1161). The save replaces the
schematic's copy of the library symbol under the dialog: every page of the dialog must still be drawn, and OK must keep
what the Symbol Editor saved (here the pin numbers, hidden), not write back what the dialog read when it opened.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# In the Symbol Editor: the save button and the "Show Pin Number" box of the Properties panel
EDITOR_SAVE = ( 83, 45 )
SHOW_PIN_NUMBER = ( 1143, 385 )

# In Symbol Properties: the Pin Functions, Pin Map and Embedded Files tabs, and OK
DIALOG_TABS = ( ( 497, 303 ), ( 600, 303 ), ( 708, 303 ) )
DIALOG_OK = ( 1200, 858 )

SYMBOL = '(symbol "pic_programmer:74LS125"'


def case( session, arguments ):
    session.start_editor( 'sch' )
    schematic = session.window_id

    def front( window ):
        session._run( [ 'xdotool', 'windowraise', str( window ) ], check = False )
        session.focus( window )
        session.wait_idle()

    def check_running( after ):
        session.check( session.editor.poll() is None, 'the editor ended (%s) %s' % ( session.editor.poll(), after ) )

    # The Symbol Editor on the schematic's own copy of U2's symbol, then Symbol Properties on U2 beside it
    session.click( *session.position( 'sch', 'symbol_click' ) )
    session.wait_idle()
    session.key( 'ctrl+e', window = schematic )
    editor = session.wait_for_window( r'Symbol Editor' )
    session.wait_idle()

    front( schematic )
    session.double_click( *session.position( 'sch', 'symbol_click' ) )
    dialog = session.wait_for_window( r'Symbol Properties' )
    session.wait_idle()

    front( editor )
    session.click( *SHOW_PIN_NUMBER )
    session.wait_idle()
    session.click( *EDITOR_SAVE )
    session.wait_idle()

    front( dialog )

    for tab in DIALOG_TABS:
        session.click( *tab )
        session.wait_idle()
        check_running( 'on a page of Symbol Properties' )

    session.click( *DIALOG_OK )
    session.wait_idle()
    check_running( 'on OK' )

    front( schematic )
    before = os.stat( session.project_path ).st_mtime_ns
    session.key( 'ctrl+s', window = schematic )
    harness.wait_for( lambda: os.stat( session.project_path ).st_mtime_ns != before, 20, 'the schematic to be saved' )

    with open( session.project_path, 'r', encoding = 'utf-8' ) as handle:
        text = handle.read()

    start = text.index( SYMBOL )
    copy = text[start:text.index( '(property', start )]
    session.check( re.search( r'\(pin_numbers\s+\(hide yes\)', copy ) is not None,
                   'the pin numbers the Symbol Editor hid are shown again: %r' % copy )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_saved_under_properties' ) )

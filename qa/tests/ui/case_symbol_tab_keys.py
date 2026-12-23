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
The symbol editor's tab keys (#1052), pinned ahead of #1028 and of #917's slice for this editor. Three symbols are open,
each in a tab of its own: 74LS125, BC237 and BC307, the last one active. Ctrl+Tab goes to the tab used last (BC237), and
pressed again comes back to BC307. Ctrl+Shift+Tab goes the other way round the order of use, to 74LS125. Ctrl+W then
closes that tab, and the two left still step.

Ctrl+W closes the two tabs left as well, and the editor stays open. The canvas is hidden then, so the focus is put on
the SCH Library panel's symbol list for the rest. T B typed there opens the Symbol Wizard, which needs no open symbol.
With no tab to close, Ctrl+W goes on to File > Close, whose key it is too, and closes the editor's window.

It takes three tabs: with two, both keys go to the other tab, so neither a lost Shift nor swapped directions would show.
With three, only the tab used last comes back on a second press, and only the other direction finds the third tab.

A double-click on a row of the SCH Library panel opens its symbol, in the tab of the one opened before it until that tab
is made permanent, by a double-click on it. That turns its name from italic to upright, which does not show here: the
harness's fonts have no italic face. BC307 opening in a third place on the strip shows it instead.

The window's title does not name the symbol, so the tab strip shows which tab is active. It is compared between captures
of this run: there is no reference picture. The active tab has a dotted ring while the strip has the focus, so the
canvas has it for every capture; a ring that came or went would otherwise pass for a tab that changed.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.symbol_editor import POINTER_REST, open_symbol_editor

# The tab strip: the rows just above the canvas, as in the schematic editor, and wide enough for the three tabs
STRIP_HEIGHT = 32
STRIP_WIDTH = 480

# On the names of the first two tabs, from the strip's left end and top edge
FIRST_TAB = ( 40, 17 )
SECOND_TAB = ( 128, 17 )

# From the strip's left end: a stretch inside the third tab, clear of the second, and one of bare strip to compare
THIRD_TAB_LEFT = 210
BARE_STRIP_LEFT = 400
STRETCH_WIDTH = 40

# In the SCH Library panel: the rows of the symbols to open beside 74LS125, which the editor opens with
BC237_ROW = ( 60, 820 )
BC307_ROW = ( 60, 845 )


def case( session, arguments ):
    open_symbol_editor( session )

    canvas_x, canvas_y, _, canvas_height = session.canvas_rectangle()
    strip_x, strip_y = canvas_x, canvas_y - STRIP_HEIGHT
    strip = ( strip_x, strip_y, STRIP_WIDTH, STRIP_HEIGHT )

    def stretch( left ):
        return ( strip_x + left, strip_y, STRETCH_WIDTH, STRIP_HEIGHT )

    def settled( name, region = strip ):
        # The canvas takes the focus when the pointer enters it, and keeps it. The pointer then rests off the strip,
        # where a tab under it is drawn differently
        session.move( canvas_x + 40, canvas_y + canvas_height - 40 )
        session.wait_input_handled()
        session.move( *POINTER_REST )
        session.wait_input_handled()
        return session.capture( name, region )

    def open_symbol( row, name ):
        before = settled( 'before_' + name )
        session.double_click( *row )
        session.wait_for_change( strip, before )
        return settled( name + '_open' )

    def make_permanent( tab ):
        session.double_click( strip_x + tab[0], strip_y + tab[1] )
        session.wait_editor_quiet()

    def press( key, name ):
        before = settled( 'before_' + name )
        session.key( key )
        session.wait_for_change( strip, before )
        return settled( name )

    def is_same( first, second ):
        return not session.pictures_differ( first, second )

    make_permanent( FIRST_TAB )
    open_symbol( BC237_ROW, 'bc237' )
    make_permanent( SECOND_TAB )
    third_place = settled( 'third_place_bare', stretch( THIRD_TAB_LEFT ) )
    session.check( is_same( third_place, settled( 'bare_strip', stretch( BARE_STRIP_LEFT ) ) ),
                   'the strip is not bare where the third tab should open' )
    third = open_symbol( BC307_ROW, 'bc307' )
    session.check( not is_same( third_place, settled( 'third_place_taken', stretch( THIRD_TAB_LEFT ) ) ),
                   'BC307 took over the tab of BC237 instead of opening a third one' )

    # Ctrl+Tab goes to the tab used last, so a second press comes back
    second = press( 'ctrl+Tab', 'after_ctrl_tab' )
    session.check( is_same( third, press( 'ctrl+Tab', 'after_second_ctrl_tab' ) ),
                   'Ctrl+Tab twice did not come back to the tab it started from' )

    # Ctrl+Shift+Tab goes the other way round, to the tab used longest ago
    first = press( 'ctrl+shift+Tab', 'after_ctrl_shift_tab' )
    session.check( not is_same( first, second ), 'Ctrl+Shift+Tab went to the same tab as Ctrl+Tab' )

    # Ctrl+W closes the active tab, and the two left step to and fro
    closed = press( 'ctrl+w', 'after_ctrl_w' )
    session.check( not any( is_same( closed, before ) for before in ( first, second, third ) ),
                   'Ctrl+W left the three tabs open' )
    press( 'ctrl+Tab', 'after_close_ctrl_tab' )
    session.check( is_same( closed, press( 'ctrl+Tab', 'after_close_second_ctrl_tab' ) ),
                   'with two tabs left, Ctrl+Tab twice did not come back to the tab it started from' )

    # Ctrl+W closes the last two tabs too, and not the editor
    window = session.window_id

    def is_editor_open():
        return window in session.search_windows( 'Symbol Editor' )

    last = press( 'ctrl+w', 'after_second_ctrl_w' )
    session.key( 'ctrl+w' )
    session.wait_for_change( strip, last )
    session.wait_idle()
    session.check( is_editor_open(), 'Ctrl+W closed the editor with its last tab' )

    # With no symbol open the canvas is hidden, and the list still passes the letters of a key sequence on
    session.click( *BC237_ROW )
    session.wait_idle()
    session.key( 't', 'b', refocus = False )
    wizard = session.wait_for_window( r'^Symbol Wizard$' )
    session.key( 'Escape', window = wizard )
    session.key( 'alt+n', window = session.wait_for_window( r'^Confirm$' ) )
    harness.wait_for( lambda: session.find_window( r'^Symbol Wizard$' ) is None, 10 * harness.TIME_SCALE,
                      'No to close the Symbol Wizard' )

    # With no tab left, Ctrl+W is File > Close
    session.click( *BC237_ROW )
    session.wait_idle()
    session.key( 'ctrl+w', refocus = False )
    harness.wait_for( lambda: not is_editor_open(), 30, 'Ctrl+W with no tab open to close the editor' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_tab_keys' ) )

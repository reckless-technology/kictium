#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
"""
The PCB editor's document tabs with only the board open. A strip of one tab shows the board's file name over the canvas.
Editing the board puts the modified mark on the tab, and saving takes it off. Ctrl+Tab has nothing to switch to and
leaves the board as it was, a key sequence typed straight after it still reaches the canvas, and Ctrl+F4 closes the board's
tab, which closes the editor.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

STRIP_WIDTH = 360     # the tab and a little of the empty strip after it


def strip_region( session ):
    """The strip: the rows of the window above the canvas, down from where the canvas began before there was a strip."""
    x, y, width, height = session.canvas_rectangle()
    strip_height = session.canvas_shift( 'pcbnew' )
    return ( x, y - strip_height, STRIP_WIDTH, strip_height )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    strip = strip_region( session )

    # The strip is always there, even for one document
    session.check_picture( 'strip', strip )

    # With one document, Ctrl+Tab changes nothing
    before = session.capture( 'before_tab_key', session.region( 'pcbnew_board' ) )
    # (Ctrl is held past the Tab so the layer-preset switcher's key-state query sees it however late it runs: that
    # switcher must not take Ctrl+Tab from the document tabs, and the case does not depend on timing.)
    session.key_holding( [ 'ctrl' ], 'Tab' )
    session.wait_idle()
    session.check( not session.pictures_differ( before, session.capture( 'after_tab_key', session.region( 'pcbnew_board' ) ) ),
                   'Ctrl+Tab changed the view with one document open' )
    session.key_holding( [ 'ctrl', 'shift' ], 'Tab' )
    session.wait_idle()
    session.check( not session.pictures_differ( before, session.capture( 'after_shift_tab_key', session.region( 'pcbnew_board' ) ) ),
                   'Ctrl+Shift+Tab changed the view with one document open' )

    # Editing the board puts the mark on its tab: a part is picked and nudged
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.key( 'ctrl+Right' )
    session.wait_title( r'^\*', 15 )
    session.wait_idle( strip )
    session.check_picture( 'strip_modified', strip )

    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 30 )
    session.wait_idle( strip )
    session.check_picture( 'strip_saved', strip )

    # Ctrl+F4 closes the board's tab and so the editor, which has nothing unsaved to ask about now
    session.key( 'ctrl+F4' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'Ctrl+F4 to close the editor' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'document_tabs' ) )

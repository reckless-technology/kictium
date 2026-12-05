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
The schematic editor's sheet tabs. The root sheet is a tab from the start. Opening a sheet from the hierarchy navigator
adds a tab for it and shows it, a click on a tab goes to that sheet, Ctrl+Tab goes back to the sheet shown before, and
closing a tab with Ctrl+F4 shows the tab that takes its place and leaves the sheet in the hierarchy and its file
alone, so it opens again. Editing a sheet puts the modified mark on its tab, and saving takes it off.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

STRIP_WIDTH = 640

# The rows of the hierarchy navigator
ROOT_ROW = ( 125, 98 )
VERTICAL_ROW = ( 125, 123 )
HORIZONTAL_ROW = ( 125, 148 )

# The tabs, in the order the sheets were opened, along the strip
ROOT_TAB = ( 350, 82 )
VERTICAL_TAB = ( 555, 82 )

# U301A, the op-amp of the horizontal sheet, zoomed to fit
SYMBOL_POINT = ( 790, 620 )


def strip_region( session ):
    """The strip: the rows of the window above the canvas, down from where the canvas began before there was a strip."""
    x, y, width, height = session.canvas_rectangle()
    strip_height = session.canvas_shift( 'eeschema' )
    return ( x, y - strip_height, STRIP_WIDTH, strip_height )


def case( session, arguments ):
    session.start_editor( 'eeschema', project_file = 'complex_hierarchy.kicad_sch' )
    strip = strip_region( session )

    # The root sheet alone
    session.check_picture( 'root_only', strip )

    # Opening a sheet from the hierarchy navigator adds its tab and shows the sheet
    session.click( *VERTICAL_ROW )
    session.wait_title( r'ampli_ht_vertical', 15 )
    session.wait_idle( strip )
    session.check_picture( 'vertical_open', strip )

    session.click( *HORIZONTAL_ROW )
    session.wait_title( r'ampli_ht_horizontal', 15 )
    session.wait_idle( strip )
    session.check_picture( 'both_open', strip )

    # A click on the root tab shows the root sheet, and one on the vertical tab that sheet
    session.click( *ROOT_TAB )
    session.wait_no_title( r'ampli_ht', 15 )
    session.click( *VERTICAL_TAB )
    session.wait_title( r'ampli_ht_vertical', 15 )

    # Ctrl+Tab goes back to the sheet shown before, the root
    session.key( 'ctrl+Tab' )
    session.wait_no_title( r'ampli_ht', 15 )
    session.wait_idle( strip )
    session.check_picture( 'root_by_key', strip )

    # Ctrl+F4 closes the active tab. With the vertical sheet's closed, the horizontal one that follows it is shown
    session.click( *VERTICAL_TAB )
    session.wait_title( r'ampli_ht_vertical', 15 )
    session.key( 'ctrl+F4' )
    session.wait_title( r'ampli_ht_horizontal', 15 )
    session.wait_idle( strip )
    session.check_picture( 'vertical_closed', strip )

    # The sheet itself is untouched: nothing is modified, and its row in the navigator opens it again
    session.check( not re.search( r'^\*', session.window_title() ), 'closing a tab modified the schematic' )
    session.click( *VERTICAL_ROW )
    session.wait_title( r'ampli_ht_vertical', 15 )
    session.wait_idle( strip )
    session.check_picture( 'vertical_reopened', strip )

    # Editing a sheet puts the mark on its tab, and saving takes it off
    session.click( *HORIZONTAL_ROW )
    session.wait_title( r'ampli_ht_horizontal', 15 )
    session.click( *SYMBOL_POINT )
    session.key( 'ctrl+Right' )
    session.wait_title( r'^\*', 15 )
    session.wait_idle( strip )
    session.check_picture( 'modified', strip )

    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 30 )
    session.wait_idle( strip )
    session.check_picture( 'saved', strip )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sheet_tabs', demo = 'complex_hierarchy' ) )

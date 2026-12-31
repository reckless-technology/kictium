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
A sheet pointed at a file which cannot be loaded (#1206). The sheet was the only user of its screen, which was deleted
to load the new file and, when the load failed, handed back to the sheet. With the file name of the demo's pic_sockets
sheet selected, the Properties panel is given the name of a truncated file, the change is confirmed and the partial load
is canceled; the sheet must still open from the hierarchy, and be saved with its symbols.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# In the schematic editor's window (1600 x 1000) on the demo's root sheet: the file name under the sheet's symbol, the
# Text row of the Properties panel, and the sub-sheet's row in the hierarchy navigator
SHEETFILE_FIELD = ( 1066, 520 )
PROPERTIES_TEXT = ( 1520, 229 )
SUB_SHEET_ROW = ( 130, 123 )

# Both ends of a wire on blank paper of the sub-sheet
WIRE_START = ( 400, 800 )
WIRE_END = ( 560, 800 )


def read( path ):
    with open( path, encoding = 'utf-8' ) as file:
        return file.read()


def count_symbols( path ):
    """The number of symbols placed on the sheet in the schematic file at path."""
    return len( re.findall( r'\(symbol\s+\(lib_id ', read( path ) ) )


def case( session, arguments ):
    session.start_editor( 'sch' )

    with open( os.path.join( session.project_directory, 'broken.kicad_sch' ), 'w' ) as file:
        file.write( '(kicad_sch (version 20250114) (generator "eeschema") (lib_symbols' )

    session.click( *SHEETFILE_FIELD )
    session.wait_idle()
    session.click( *PROPERTIES_TEXT )
    session.key( 'ctrl+a', refocus = False )
    session.key( *list( 'broken' ), 'period', *'kicad', 'underscore', *'sch', refocus = False )

    def answer( button, what ):
        """Do what asks a question, and wait for the question's window."""
        before = { window[0] for window in session.mapped_windows() }
        button()

        def question():
            return [ window for window in session.mapped_windows() if window[0] not in before and window[4] > 100 ]

        asked = harness.wait_for( question, 30, what )
        session.wait_idle()
        return asked[0][0]

    # Both questions have their default answer: change the link, and then do not use the partial schematic
    confirm = answer( lambda: session.key( 'Return', refocus = False ), 'the question before the link changes' )
    failed = answer( lambda: session.key( 'Return', window = confirm ), 'the error which offers the partial load' )
    session.key( 'Return', window = failed )
    session.wait_idle()

    sub_sheet = os.path.join( session.project_directory, 'pic_sockets.kicad_sch' )
    symbol_count = count_symbols( sub_sheet )
    session.check( symbol_count > 5, 'the demo sub-sheet has %d symbols' % symbol_count )
    original = read( sub_sheet )

    session.click( *SUB_SHEET_ROW )
    session.wait_title( r'pic_sockets', 30 )
    session.wait_idle()

    # A wire on blank paper, so that Save writes the sub-sheet again from what the editor holds of it
    session.key( 'ctrl+w' )
    session.click( *WIRE_START )
    session.double_click( *WIRE_END )
    session.key( 'Escape' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: read( sub_sheet ) != original, 30, 'the sub-sheet to be saved' )
    session.wait_no_title( r'^\*', 30 )

    saved_count = count_symbols( sub_sheet )
    session.check( saved_count == symbol_count,
                   'the saved sub-sheet has %d symbols, not %d' % ( saved_count, symbol_count ) )
    session.check( session.editor.poll() is None, 'the editor stopped' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sheet_unloadable_file' ) )

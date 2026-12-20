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
Closing the root sheet's tab in the schematic editor closes the schematic (#644): the root sheet is the document. With
edits not saved the editor asks first, and cancelling leaves the editor, the sheet and the modified mark as they were;
with nothing unsaved it closes at once. What is judged is state: the editor's process, the title, the prompt's window.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The rows of the hierarchy navigator
HORIZONTAL_ROW = ( 125, 148 )
ROOT_TAB = ( 350, 82 )
ROOT_CLOSE_BUTTON = ( 481, 82 )

# U301A, the op-amp of the horizontal sheet, zoomed to fit
SYMBOL_POINT = ( 790, 620 )

SAVE_PROMPT = r'^Save Changes\?$'


def case( session, arguments ):
    session.start_editor( 'sch', project_file = 'complex_hierarchy.kicad_sch' )
    editor = session.editor

    # Edit a sheet that is not the root, so that the schematic has unsaved changes, then go to the root
    session.click( *HORIZONTAL_ROW )
    session.wait_title( r'ampli_ht_horizontal', 15 )
    session.click( *SYMBOL_POINT )
    session.key( 'ctrl+Right' )
    session.wait_title( r'^\*', 15 )
    session.click( *ROOT_TAB )
    session.wait_no_title( r'ampli_ht', 15 )

    # The close button of the root tab asks about the unsaved edits. Cancelling leaves the editor, its sheet and the
    # mark as they were
    session.click( *ROOT_CLOSE_BUTTON )
    prompt = session.wait_for_window( SAVE_PROMPT )
    session.key( 'Escape', window = prompt )
    harness.wait_for( lambda: not session.find_window( SAVE_PROMPT ), 30, 'the prompt to go' )
    session.check( editor.poll() is None, 'cancelling the prompt left the editor closed' )
    session.check( re.search( r'^\*', session.window_title() ), 'cancelling the prompt lost the modified mark' )
    session.check( not re.search( r'ampli_ht', session.window_title() ), 'cancelling the prompt left the root sheet' )

    # Saved, a close by the key (the same route) needs no prompt and ends the editor
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 30 )
    session.key( 'ctrl+F4' )
    harness.wait_for( lambda: editor.poll() is not None, 60, 'the editor to close with the root tab' )
    session.check( editor.returncode == 0, 'the editor ended with code %s' % editor.returncode )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sheet_root_close', demo = 'complex_hierarchy' ) )

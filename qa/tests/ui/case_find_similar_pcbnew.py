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
Find Similar Objects in pcbnew: under the Altium-style profile a click inside footprint U3 selects it, and Shift+F
prompts for a template object (the right of the status bar is captured). A click on U3 chooses it and the Find Similar
Objects dialog opens, which is captured. OK selects every footprint (the Object Kind row is preset to Same, the others
to Any): the Properties panel is captured with the count in its header and the board's top left with the selected
footprints drawn selected. The dialog is gone.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Find Similar Objects'


def case( session, arguments ):
    session.start_editor( 'pcbnew' )

    # inside the body of U3, clear of its pads and its text
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'selected', session.region( 'properties' ) )
    session.check_picture( 'board_one', session.region( 'pcbnew_board_pours' ) )

    # Shift+F asks for a template object, and the next click on one chooses it
    session.key( 'shift+f' )
    session.wait_idle( session.region( 'pcbnew_tool_message' ) )
    session.check_picture( 'prompt', session.region( 'pcbnew_tool_message' ) )
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )

    dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Find Similar Objects dialog' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == dialog[0] ][0]
    session.check_picture( 'dialog', geometry[2:6] )

    # OK: every footprint is a match, the dialog closes and the Properties panel names the whole selection
    session.key( 'Return', window = dialog[0] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )
    session.wait_idle( None )
    session.check_picture( 'matches', session.region( 'properties' ) )
    session.check_picture( 'board_all', session.region( 'pcbnew_board_pours' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'find_similar_pcbnew' ) )

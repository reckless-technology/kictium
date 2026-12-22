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
Keys that end on a slot of the menu bar, in the schematic editor (#975): what the frame puts in the menu at run time is
typed like any entry. O A (Options, Language) opens the language list as a menu, which Esc closes; F Q (File, Quit)
closes the editor, which runs on its own here.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

CLOSE_SECONDS = 30


def case( session, arguments ):
    session.start_editor( 'sch' )
    editor = session.window_id
    known = { window[0] for window in session.mapped_windows() }

    session.key( 'o', 'a' )
    session.wait_for_popup( known )

    # The menu has the grab, so the key goes to whatever has the focus and not to the editor's window
    session.key( 'Escape', refocus = False )
    session.wait_for_popup_gone( known )
    session.wait_idle()

    session.raise_window( editor )
    session.wait_idle()
    session.key( 'f', 'q' )
    harness.wait_for( lambda: editor not in { window[0] for window in session.mapped_windows() }, CLOSE_SECONDS,
                      'F Q to close the schematic editor' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'slot_keys_editor' ) )

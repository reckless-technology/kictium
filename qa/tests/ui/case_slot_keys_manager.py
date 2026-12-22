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
Keys that end on a slot that opens a dialog, in the project manager (#975): T L (Tools, Edit Local File) opens the file
dialog, and Esc closes it.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The manager is the program kictium, as in case_project_manager_menus.py
harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'pic_programmer.kicad_pro' )

DIALOG_TITLE = r'Edit File in Text Editor'


def case( session, arguments ):
    manager = session.launch( 'kicad' )
    session.wait_idle()
    session.raise_window( manager )
    session.wait_idle()

    session.key( 't', 'l', window = manager )
    dialog = session.wait_for_window( DIALOG_TITLE )

    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 15, 'the file dialog to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'slot_keys_manager' ) )

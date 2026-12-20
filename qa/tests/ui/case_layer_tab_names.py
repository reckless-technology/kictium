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
The layer tab menu's view entries (#221): Use Short, Medium and Long Layer Names and Show Layer Numbers change the
tab bar's labels (captured each time, long names being what the bar always showed), the choice is kept in the PCB
editor's settings (`aui.layer_tab_name_length`, `aui.layer_tab_numbers`) when the editor closes, and Flipped puts the
board in the flipped view exactly as View > Flip Board does (compared in the same run with the hotkey's picture) and
takes it out again.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import layer_tab_menu as steps


def case( session, arguments ):
    session.start_editor( 'pcb' )
    tab_bar = session.region( 'pcb_tab_bar' )
    board = session.region( 'pcb_board_pours' )

    session.check_picture( 'long_names', tab_bar )

    steps.open_tab_menu( session )
    steps.choose( session, 'medium_names' )
    session.check_picture( 'medium_names', tab_bar )

    steps.open_tab_menu( session )
    steps.choose( session, 'short_names' )
    session.check_picture( 'short_names', tab_bar )

    steps.open_tab_menu( session )
    steps.choose( session, 'layer_numbers' )
    session.check_picture( 'short_names_numbered', tab_bar )

    steps.open_tab_menu( session )
    steps.choose( session, 'long_names' )
    session.check_picture( 'long_names_numbered', tab_bar )

    # Flipped: the same view as the hotkey, and it goes back
    unflipped = session.capture( 'unflipped', board )
    steps.open_tab_menu( session )
    steps.choose( session, 'flipped' )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_for_change( board, unflipped )
    flipped = session.capture( 'flipped_by_menu', board )
    session.check_picture( 'flipped', board )

    steps.open_tab_menu( session )
    steps.choose( session, 'flipped' )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()
    session.check( not session.pictures_differ( session.capture( 'unflipped_again', board ), unflipped, threshold = 100 ),
                   'Flipped chosen twice does not give the board back' )

    session.key( 'ctrl+f' )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_for_change( board, unflipped )
    session.check( not session.pictures_differ( session.capture( 'flipped_by_key', board ), flipped, threshold = 100 ),
                   'the menu\'s Flipped and View > Flip Board give different pictures' )
    session.key( 'ctrl+f' )
    session.wait_idle()

    # The choices are kept in the PCB editor's settings, written when the editor closes
    steps.open_tab_menu( session )
    steps.choose( session, 'medium_names' )
    session.key( 'ctrl+shift+q' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'the editor to close' )
    settings = session.read_editor_settings( 'pcb' )
    session.check( settings['aui']['layer_tab_name_length'] == 1 and settings['aui']['layer_tab_numbers'] is True,
                   'the tab label settings were not kept: %r' % ( settings['aui'], ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_tab_names' ) )

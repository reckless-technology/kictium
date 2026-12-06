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
The layer-preset switcher has its own key, Ctrl+` (#443). Plain ` still highlights the net under the cursor. Holding Ctrl
and tapping ` opens the switcher, and releasing Ctrl applies the preset it selected: the second entry of the recently
used list, which in a new editor is alphabetical (All Copper Layers, All Layers, ...), so the first press applies All
Layers (the view as it was), the second All Copper Layers (a different view: only the copper layers remain) and the
third All Layers again, because the preset applied each time moves to the front of the list.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

PAD_POINT = ( 656, 313 )           # a pad of the PIC 40 pins part, zoomed to fit
EMPTY_POINT = ( 500, 850 )         # canvas below the board


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    # Below the heads-up display, whose coordinates follow the pointer
    board = ( 35, 260, 985, 360 )

    # Plain ` highlights the net under the cursor, and does not open a switcher
    start = session.capture( 'start', board )
    session.move( *PAD_POINT )
    session.wait_idle()
    session.key( 'grave', refocus = False )
    session.wait_idle()
    session.check( session.pictures_differ( start, session.capture( 'highlighted', board ) ),
                   'plain ` did not highlight the net under the cursor' )

    # Give the canvas the keyboard
    session.click( *EMPTY_POINT )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()

    # The first Ctrl+` selects the second entry, All Layers: the view stays as it was
    session.key_holding( [ 'ctrl' ], 'grave' )
    session.wait_idle()
    all_layers = session.capture( 'all_layers', board )
    # (the net highlight stays on, so compare with the picture taken with it on)
    session.key_holding( [ 'ctrl' ], 'grave' )
    session.wait_idle()
    copper = session.capture( 'all_copper_layers', board )
    session.check( session.pictures_differ( all_layers, copper ), 'the second Ctrl+` did not change the view' )

    session.key_holding( [ 'ctrl' ], 'grave' )
    session.wait_idle()
    session.check( not session.pictures_differ( all_layers, session.capture( 'all_layers_again', board ) ),
                   'the third Ctrl+` did not return to All Layers' )

if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'preset_switcher_key' ) )

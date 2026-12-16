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
The symbol editor's Library Options (#303, P6c), Altium's Tools > Document Options. The case opens the demo's 74LS125
in the symbol editor as ui_symbol_models_panel does; T D shows the Properties panel in its Library Options mode
(Selection Filter, and General: units, grid, visible grid, snap to grid, the snap inference options, show hidden pins
and show hidden fields). Captured: the Properties pane.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor

# The Properties pane at the right of the 1600 by 1000 window, from its "Properties" caption to its frame's bottom
PROPERTIES_PANE = ( 1299, 64, 300, 777 )


def case( session, arguments ):
    open_symbol_editor( session )
    session.move( 1500, 950 )
    session.wait_idle()
    window = session.window_geometry( session.window_id )

    shown = session.capture( 'symbol_shown', window )
    session.key( 't', 'd' )
    session.wait_for_change( window, shown )
    session.move( 1500, 950 )
    session.wait_idle()
    session.check_picture( 'library_options', PROPERTIES_PANE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'library_options' ) )

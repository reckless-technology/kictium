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
The layer tab bar: visible under the Altium-style profile, and a click on the B.Cu tab makes that layer active, shown by
the tab, the layer box in the toolbar and the heads-up display.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

LAYER_BOX_REGION = ( 706, 66, 190, 36 )



def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    tab_bar_region = session.region( 'pcbnew_tab_bar' )
    hud_region = session.region( 'pcbnew_hud' )
    session.check_picture( 'tabs', tab_bar_region )

    # the B.Cu tab ("bottom_layer": the demo board names its copper layers)
    session.click( *session.position( 'pcbnew', 'bottom_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.check_picture( 'tabs_bottom_active', tab_bar_region )
    session.check_picture( 'layer_box_bottom', LAYER_BOX_REGION )
    session.check_picture( 'hud_bottom', hud_region )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_tab_bar' ) )

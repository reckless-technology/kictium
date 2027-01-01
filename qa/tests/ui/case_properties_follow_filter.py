#!/usr/bin/env python3
#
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
The Properties panel follows the Selection Filter pane even when the change falls within the program's UI update
interval (#1263).  That interval is made very long here, so that every change does.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.advanced_settings['UpdateUIEventInterval'] = 100000
    session.start_editor( 'pcb' )
    session.wait_idle()
    panels = session.region( 'properties_panel_full' )

    # Switch tracks off in the Selection Filter pane: the Properties panel follows
    session.click( panels[0] + 18, panels[1] + 758 )
    session.wait_idle( panels )
    session.check_picture( 'tracks_off_in_pane', panels )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'properties_follow_filter' ) )

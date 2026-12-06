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
The Properties panel with nothing selected shows the document's own properties (#216): in the eeschema editor, the
captures show the panel as it opens, and an edit of the Selection Filter in one place shows in the other.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.start_editor( 'eeschema' )
    session.wait_idle()
    panels = session.region( 'properties_panel_full' )
    session.check_picture( 'empty_selection', panels )

    # Switch wires off in the Properties panel: the Selection Filter pane follows, and All items goes off
    session.click( panels[0] + 406, panels[1] + 189 )
    session.wait_idle( panels )
    session.check_picture( 'wires_off_in_properties', panels )

    # And back on in the Selection Filter pane: the Properties panel follows
    session.click( panels[0] + 257, panels[1] + 781 )
    session.wait_idle( panels )
    session.check_picture( 'wires_on_in_pane', panels )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'document_properties_eeschema' ) )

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
A schematic from before KiCad 6 with two names on one bus asks which of them to keep (#1246). The project's sheet has
one such bus, in two wires, with D[0..7] on one and E[0..7] on the other, and three buses with one name each, one of
them named twice: the Migrate Buses dialog must open and list the first alone, which is captured.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Migrate Buses'


def case( session, arguments ):
    session.launch( 'sch', project_file = 'bus_migration.sch' )

    dialog = session.wait_for_window( DIALOG_TITLE, 30 )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == dialog ][0]
    session.check_picture( 'dialog', geometry[2:6] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'bus_migration', demo = 'bus_migration' ) )

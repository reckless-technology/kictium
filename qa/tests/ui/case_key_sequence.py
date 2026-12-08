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
A key sequence: in the PCB editor under the Altium-style profile a fast P then T starts Route Single Track, and Esc ends
it.

The sequence is typed at 25 ms between keys, inside the sequence timer and before the key hint would pop up. The
editor shows the running tool in the status bar's last field and, while routing, the routing settings in the message
panel; both are captured. The first Esc ends the route being laid, the second leaves the tool.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the message panel and the status bar along the bottom of the window
STATUS_REGION = ( 0, 938, 1600, 62 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    idle = session.capture( 'idle', STATUS_REGION )

    session.key( 'p', 't' )
    session.wait_for_change( STATUS_REGION, idle )
    session.check_picture( 'routing', STATUS_REGION )

    session.key( 'Escape' )
    session.wait_idle( STATUS_REGION )
    session.key( 'Escape' )
    session.wait_idle( STATUS_REGION )
    session.check_picture( 'ended', STATUS_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'key_sequence' ) )

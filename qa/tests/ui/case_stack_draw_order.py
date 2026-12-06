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
The stack draw order under the Altium-style profile (#168), on the demo board, which has copper and silkscreen on both
sides: seen from above with the front copper active (the front layers over the back ones, in stack order), flipped with
View > Flip Board (the order from the bottom side), and with the B.Cu tab made active (that layer comes to the top).
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    board_region = session.region( 'pcbnew_board_pours' )

    # (a) from above, F.Cu active: the front layers over the back ones
    session.check_picture( 'top_front_active', board_region )

    # (c) the B.Cu tab: the active layer comes to the top of the stack
    baseline = session.capture( 'before_back_active', board_region )
    session.click( *session.position( 'pcbnew', 'bottom_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.wait_for_change( board_region, baseline )
    session.check_picture( 'top_back_active', board_region )

    # (b) View > Flip Board (its hotkey under the profile), B.Cu still active: the bottom side's order
    baseline = session.capture( 'before_flip', board_region )
    session.key( 'ctrl+f' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.wait_for_change( board_region, baseline )
    session.check_picture( 'flipped_back_active', board_region )

    # the front copper active again, flipped: it comes to the top over the back layers
    baseline = session.capture( 'before_front_active', board_region )
    session.click( *session.position( 'pcbnew', 'front_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.wait_for_change( board_region, baseline )
    session.check_picture( 'flipped_front_active', board_region )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'stack_draw_order' ) )

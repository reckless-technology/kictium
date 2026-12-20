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
Net color override and net highlight keys (#223). The test board has two nets of top-layer tracks, and the project gives
SIG a color of its own (white, which differs in luminance from the copper's). Net colors are off at first, so a SIG
track draws in the copper color. F5 turns the override on: the same pixels take SIG's color, and OTHER's track stays
in the copper color. F5 again turns it off and they go back. Ctrl+click on a SIG track highlights the net, so OTHER's
track dims and SIG's does not, and the heads-up display names the net, its length and its node count; Shift+C clears
the highlight and the dimming goes. The pictures are compared with stored references.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.colors import luma, is_pale
from ui_common.net_colors import NET_COLOR, OTHER_TRACK, SIG_TRACK

HEADS_UP_REGION = harness.CanvasTop( 40, 110, 380, 110 )
BOARD_REGION = ( 35, 105, 985, 800 )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'net_color_override.kicad_pcb' )

    # Override off to begin with: SIG draws in the copper color like OTHER
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()
    copper = session.pixel( *OTHER_TRACK )
    session.check( session.pixel( *SIG_TRACK ) == copper, 'SIG does not draw in the copper color before F5' )
    session.check_picture( 'off', BOARD_REGION )

    # F5 turns the override on
    session.key( 'F5' )
    session.check( abs( luma( NET_COLOR ) - luma( copper ) ) > 40, 'the test colors do not differ in luminance' )
    harness.wait_for( lambda: is_pale( session.pixel( *SIG_TRACK ), copper ), 15, 'F5 to draw SIG in its own color' )
    session.check( session.pixel( *OTHER_TRACK ) == copper, 'OTHER changed color although it has none' )
    session.wait_idle()
    session.check_picture( 'on', BOARD_REGION )

    # F5 again turns it off
    session.key( 'F5' )
    harness.wait_for( lambda: session.pixel( *SIG_TRACK ) == copper, 15, 'the second F5 to take the color off' )

    # Ctrl+click highlights the net and dims the rest, and the heads-up display says what it is
    session.click( *SIG_TRACK, modifier = 'ctrl' )
    session.move( *session.position( 'pcb', 'canvas_center' ) )

    # Waited for rather than read once: on a loaded machine the screen can be still before the dimming is drawn. If it
    # never comes, the board and heads-up display are saved, to show whether the net was highlighted at all (#889)
    try:
        harness.wait_for( lambda: luma( session.pixel( *OTHER_TRACK ) ) < luma( copper ) - 10, 15,
                          'Ctrl+click to dim the other net' )
    except harness.CaseFailure:
        session.capture( 'not_dimmed', BOARD_REGION )
        session.capture( 'not_dimmed_heads_up', HEADS_UP_REGION )
        raise

    session.wait_idle()
    session.check( luma( session.pixel( *SIG_TRACK ) ) >= luma( copper ), 'the highlighted net dimmed' )
    session.check_picture( 'highlight', BOARD_REGION )
    session.check_picture( 'highlight_heads_up', HEADS_UP_REGION )

    # Shift+C clears it
    session.key( 'shift+c' )
    harness.wait_for( lambda: session.pixel( *OTHER_TRACK ) == copper, 15, 'Shift+C to take the dimming off' )
    session.check_picture( 'cleared', BOARD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'net_color_override', demo = 'net_color_override' ) )

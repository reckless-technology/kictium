#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <https://www.gnu.org/licenses/>.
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

# Points on the zoomed-to-fit test board in the 1600x1000 window
SIG_TRACK = ( 350, 386 )      # on the long horizontal track of SIG
OTHER_TRACK = ( 350, 621 )    # on the track of OTHER
HEADS_UP_REGION = harness.CanvasTop( 40, 110, 380, 110 )
BOARD_REGION = ( 35, 105, 985, 800 )

# The color the project gives SIG. The theme draws tracks a little transparent, so a pixel is compared by luminance.
NET_COLOR = ( 255, 255, 255 )


def luminance( color ):
    """The Rec. 709 luma of an ( red, green, blue ), 0 to 255. Judged by luminance, never by hue."""
    red, green, blue = color
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def pale( color, copper ):
    """Whether a pixel is clearly lighter than the copper color (the net's own color, white, is)."""
    return luminance( color ) > luminance( copper ) + 40


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'net_color_override.kicad_pcb' )

    # Override off to begin with: SIG draws in the copper color like OTHER
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    copper = session.pixel( *OTHER_TRACK )
    session.check( session.pixel( *SIG_TRACK ) == copper, 'SIG does not draw in the copper color before F5' )
    session.check_picture( 'off', BOARD_REGION )

    # F5 turns the override on
    session.key( 'F5' )
    session.check( abs( luminance( NET_COLOR ) - luminance( copper ) ) > 40, 'the test colors do not differ in luminance' )
    harness.wait_for( lambda: pale( session.pixel( *SIG_TRACK ), copper ), 15, 'F5 to draw SIG in its own color' )
    session.check( session.pixel( *OTHER_TRACK ) == copper, 'OTHER changed color although it has none' )
    session.wait_idle()
    session.check_picture( 'on', BOARD_REGION )

    # F5 again turns it off
    session.key( 'F5' )
    harness.wait_for( lambda: session.pixel( *SIG_TRACK ) == copper, 15, 'the second F5 to take the color off' )

    # Ctrl+click highlights the net and dims the rest, and the heads-up display says what it is
    session.click( *SIG_TRACK, modifier = 'ctrl' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    dimmed = session.pixel( *OTHER_TRACK )
    session.check( luminance( dimmed ) < luminance( copper ) - 10, 'the other net did not dim: %s against %s' % ( dimmed, copper ) )
    session.check( luminance( session.pixel( *SIG_TRACK ) ) >= luminance( copper ), 'the highlighted net dimmed' )
    session.check_picture( 'highlight', BOARD_REGION )
    session.check_picture( 'highlight_heads_up', HEADS_UP_REGION )

    # Shift+C clears it
    session.key( 'shift+c' )
    harness.wait_for( lambda: session.pixel( *OTHER_TRACK ) == copper, 15, 'Shift+C to take the dimming off' )
    session.check_picture( 'cleared', BOARD_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'net_color_override', demo = 'net_color_override' ) )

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
Editor-wide keys reach the tools whatever has the focus in the frame (#414). The focus is put in a panel by a
click on a check box of the selection filter, and F5 (the net color override, #223) then draws SIG in its own color, and F5 again takes it off:
it used to act only once the canvas had the focus. A letter typed into the Search panel's text box stays the box's own:
Q, which toggles the units on the canvas, fills the box and leaves the units alone.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_net_color_override import SIG_TRACK, OTHER_TRACK, NET_COLOR, luminance, pale

TRACKS_CHECK_BOX = ( 1070, 825 )    # "Tracks" in the selection filter, a control that takes the focus on every platform


def case( session, arguments ):
    session.start_editor( 'pcbnew', project_file = 'net_color_override.kicad_pcb' )
    copper = session.pixel( *OTHER_TRACK )
    session.check( session.pixel( *SIG_TRACK ) == copper, 'SIG does not draw in the copper color before F5' )
    session.check( abs( luminance( NET_COLOR ) - luminance( copper ) ) > 40, 'the test colors do not differ in luminance' )

    # A click on a check box of the panel puts the focus there, off the canvas. The pointer stays over the panel: over the
    # canvas it would take the focus back.
    session.click( *TRACKS_CHECK_BOX )
    session.wait_idle()

    session.key( 'F5', refocus = False )
    harness.wait_for( lambda: pale( session.pixel( *SIG_TRACK ), copper ), 15, 'F5 to draw SIG in its own color' )
    session.check( session.pixel( *OTHER_TRACK ) == copper, 'OTHER changed color although it has none' )

    session.key( 'F5', refocus = False )
    harness.wait_for( lambda: session.pixel( *SIG_TRACK ) == copper, 15, 'the second F5 to take the color off' )

    # Typing in a text box is the box's: Q would toggle the units on the canvas
    box = session.region( 'pcbnew_search_box' )
    units = session.region( 'pcbnew_units' )

    session.key( 'shift+F12' )
    session.wait_idle( box )
    session.click( *session.position( 'pcbnew', 'search_box' ) )
    empty = session.capture( 'box_empty', box )
    before_units = session.capture( 'units_before', units )

    session.key( 'q' )
    session.wait_for_change( box, empty )
    session.check( not session.pictures_differ( before_units, session.capture( 'units_after', units ) ),
                   'Q typed into the search box toggled the units' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'panel_function_keys', demo = 'net_color_override' ) )

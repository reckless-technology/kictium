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
#
"""
Function keys go to the view that is shown. With the 3D view shown in the Board tab and the focus in a panel (a check
box of the selection filter), F5, which draws a net in its own color on the 2D canvas, reaches the 3D view's tools and
does nothing there: when 2 shows the 2D canvas again, SIG's track is still in the copper color. With the 2D canvas
shown, the same F5 from the same check box still draws SIG in its own color, and F5 again takes it off.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.docked_3d import park_pointer, switch
from ui_common.net_colors import SIG_TRACK, OTHER_TRACK, NET_COLOR, TRACKS_CHECK_BOX
from ui_common.colors import luma, is_pale


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'net_color_override.kicad_pcb' )
    canvas = session.canvas_rectangle()
    region = canvas
    x, y, width, height = canvas

    park_pointer( session, canvas )
    session.wait_idle( region )
    copper = session.pixel( *OTHER_TRACK )
    session.check( session.pixel( *SIG_TRACK ) == copper, 'SIG does not draw in the copper color before F5' )
    session.check( abs( luma( NET_COLOR ) - luma( copper ) ) > 40,
                   'the test colors do not differ in luminance' )
    board_2d = session.capture( 'board_2d', region )

    # 3D shown, the focus in a panel: F5 changes nothing in 3D, and nothing behind it
    switch( session, '3', region, board_2d, '3D Layout Mode' )
    view_3d = session.capture( 'view_3d', region )
    session.click( *TRACKS_CHECK_BOX )
    session.wait_idle()
    session.key( 'F5', refocus = False )
    session.wait_idle( region )
    session.check( not session.pictures_differ( view_3d, session.capture( 'view_3d_after_f5', region ) ),
                   'F5 changed the 3D view' )

    # A click on the 3D view's empty space gives it the focus; 2 then shows the 2D canvas, which F5 did not touch
    session.click( x + 12, y + height - 12 )
    switch( session, '2', region, view_3d, '2D Layout Mode' )
    park_pointer( session, canvas )
    session.wait_idle( region )
    session.check( session.pixel( *SIG_TRACK ) == copper, 'F5 typed with the 3D view shown drew SIG in its own color' )

    # With the 2D canvas shown, the same key from the same control does its work
    session.click( *TRACKS_CHECK_BOX )
    session.wait_idle()
    session.key( 'F5', refocus = False )
    harness.wait_for( lambda: is_pale( session.pixel( *SIG_TRACK ), copper ), 15,
                      'F5 to draw SIG in its own color in 2D' )

    session.key( 'F5', refocus = False )
    harness.wait_for( lambda: session.pixel( *SIG_TRACK ) == copper, 15, 'the second F5 to take the color off' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'docked_3d_keys', demo = 'net_color_override' ) )

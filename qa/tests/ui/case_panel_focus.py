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
Shift+F5 moves the focus between the canvas and the last panel: with Search open and its box clicked, a click on the
canvas, Shift+F5 and typing "R1" fills the box. A second Shift+F5 returns the focus to the canvas, where Q toggles
the units (the status bar) and leaves the box as it was.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    box = session.region( 'pcbnew_search_box' )
    units = session.region( 'pcbnew_units' )

    session.key( 'shift+F12' )
    session.wait_idle( box )
    session.click( *session.position( 'pcbnew', 'search_box' ) )
    session.click( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle( box )
    empty = session.capture( 'box_empty', box )

    session.key( 'shift+F5' )
    session.key( 'R', '1' )
    session.wait_for_change( box, empty )
    session.check_picture( 'box_typed', box )
    # the text alone, clear of the focus ring and of the caret that sits just after it
    text = ( box[0] + 25, box[1] + 8, 40, 20 )
    caret = [ ( 20, 0, 8, 20 ) ]
    typed = session.capture( 'box_typed_state', text )
    before_units = session.capture( 'units_before', units )

    # back to the canvas: Q toggles the units, and the box keeps what was typed in it
    session.key( 'shift+F5' )
    session.key( 'q' )
    session.wait_for_change( units, before_units )
    session.check_picture( 'units_toggled', units )
    session.check( not session.pictures_differ( typed, session.capture( 'box_after', text ), masks = caret ),
                   'the search box changed when the units were toggled' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'panel_focus' ) )

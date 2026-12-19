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
The modes of a move: N cycles the moving part's net lines Pad To Pad, Breaks, Hidden and back, the heads-up display
saying which; and Shift+Tab, with two parts joined by a track selected, takes the track along with them and then
leaves it.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the heads-up display with its move lines, wide enough for the net line mode's row
HUD_REGION = harness.CanvasTop( 38, 108, 520, 200 )
BOARD_REGION = harness.CanvasTop( 36, 205, 984, 600 )
# U4, a part with several pads on shared nets, so Pad To Pad and Breaks draw differently, and a point to carry it to;
# the lines are read below the heads-up display, which covers the top of the board
U4_POINT = ( 293, 335 )
CARRIED_TO = ( 600, 520 )
LINES_REGION = ( 250, 330, 700, 470 )
# the pointer's crosshair through U4's center: the first capture holds it bright and a later one dim or gone,
# depending on how soon after the pointer stopped the frame is read, and a slower machine changes that
POINTER_CROSS = [ ( 340, 0, 18, 140 ), ( 0, 184, 450, 12 ) ]
# the Selection Filter's "All items" and "Footprints" boxes, to leave only footprints selectable
FILTER_ALL_ITEMS = ( 1076, 783 )
FILTER_FOOTPRINTS = ( 1076, 804 )
# a pixel in each of those check boxes' corners, orange when checked and the panel's gray when not
FILTER_ALL_ITEMS_CORNER = ( 1071, 778 )
FILTER_FOOTPRINTS_CORNER = ( 1071, 799 )
CHECKED = ( 224, 160, 56 )
UNCHECKED = ( 27, 26, 29 )
# R3 and R4, joined by a track between their pads, a point inside them to pick them up by, and the board near them
JOINED_PARTS_POINT = ( 170, 620 )
JOINED_REGION = ( 40, 600, 360, 260 )
# the display's "Moving N Object(s)" row
COUNT_ROW = harness.CanvasTop( 38, 196, 200, 18 )


def carry( session, start, end ):
    """Move the pointer from start to end in steps, as a hand does, a moment apart."""
    session.carry( start, end )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    # N cycles the net lines of a part being moved
    session.key( 'm', 'c' )
    session.click( *U4_POINT )
    carry( session, U4_POINT, CARRIED_TO )
    pad_to_pad_hud = session.capture( 'pad_to_pad_hud_taken', HUD_REGION )
    pad_to_pad = session.capture( 'pad_to_pad_board_taken', LINES_REGION )
    session.check_picture( 'pad_to_pad_hud', HUD_REGION )
    session.check_picture( 'pad_to_pad_board', LINES_REGION, fuzz = 4.0, threshold = 300 )

    session.key( 'n' )
    session.wait_for_change( HUD_REGION, pad_to_pad_hud )
    breaks = session.capture( 'breaks_board_taken', LINES_REGION )
    session.check_picture( 'breaks_hud', HUD_REGION )
    session.check_picture( 'breaks_board', LINES_REGION, fuzz = 4.0, threshold = 300 )
    session.check( session.pictures_differ( pad_to_pad, breaks ),
                   'N did not change how the net lines are drawn' )

    session.key( 'n' )
    session.wait_idle( BOARD_REGION )
    hidden = session.capture( 'hidden_board_taken', LINES_REGION )
    session.check_picture( 'hidden_hud', HUD_REGION )
    session.check_picture( 'hidden_board', LINES_REGION, fuzz = 4.0, threshold = 300 )
    session.check( session.pictures_differ( breaks, hidden, fuzz = 4.0, threshold = 100 ),
                   'Hidden draws the same as Breaks' )

    session.key( 'n' )
    session.wait_idle( BOARD_REGION )
    round_again = session.capture( 'round_again_board_taken', LINES_REGION )
    session.check( not session.pictures_differ( pad_to_pad, round_again, fuzz = 4.0, threshold = 100,
                                                masks = POINTER_CROSS ),
                   'a third N did not come back to Pad To Pad' )

    session.key( 'Escape' )
    session.key( 'Escape' )

    # Shift+Tab takes the copper between the moving parts along with them: R3 and R4 are joined by a track, so the
    # display's count goes from two objects to three, and a second Shift+Tab leaves the track where it began. Only
    # footprints are selectable, so the box takes the two parts and not the track between them.
    session.wait_idle()
    session.click( *FILTER_ALL_ITEMS )
    session.wait_for_pixel( *FILTER_ALL_ITEMS_CORNER, UNCHECKED, 'All items to be unchecked' )
    session.click( *FILTER_FOOTPRINTS )
    session.wait_for_pixel( *FILTER_FOOTPRINTS_CORNER, CHECKED, 'Footprints to be checked' )
    session.wait_idle()
    nothing_selected = session.capture( 'nothing_selected_taken', session.region( 'properties' ) )
    session.drag( 115, 598, 225, 640 )
    session.wait_for_change( session.region( 'properties' ), nothing_selected )
    session.wait_idle()
    session.key( 'm', 's' )
    # The move tool warps the pointer to the selection's origin when it starts. A move sent before the editor has
    # handled the key is overtaken by that warp (#786: the pointer read back at the origin, not at the target)
    session.wait_input_handled()
    session.move( *JOINED_PARTS_POINT )
    session.move( JOINED_PARTS_POINT[0] + 40, JOINED_PARTS_POINT[1] + 40 )
    session.move( JOINED_PARTS_POINT[0] + 42, JOINED_PARTS_POINT[1] + 40 )
    session.wait_idle( BOARD_REGION )
    two = session.capture( 'copper_off_count_taken', COUNT_ROW )
    session.check_picture( 'copper_off_count', COUNT_ROW )
    session.key( 'shift+Tab' )
    session.move( JOINED_PARTS_POINT[0] + 43, JOINED_PARTS_POINT[1] + 40 )
    session.move( JOINED_PARTS_POINT[0] + 42, JOINED_PARTS_POINT[1] + 40 )
    session.wait_for_change( COUNT_ROW, two )
    session.check_picture( 'copper_on_count', COUNT_ROW )
    session.check_picture( 'copper_on_board', JOINED_REGION, fuzz = 4.0, threshold = 300 )
    on = session.capture( 'copper_on_taken', COUNT_ROW )
    session.key( 'shift+Tab' )
    session.move( JOINED_PARTS_POINT[0] + 41, JOINED_PARTS_POINT[1] + 40 )
    session.move( JOINED_PARTS_POINT[0] + 42, JOINED_PARTS_POINT[1] + 40 )
    session.wait_for_change( COUNT_ROW, on )
    session.check( not session.pictures_differ( two, session.capture( 'copper_off_again_taken', COUNT_ROW ) ),
                   'a second Shift+Tab did not leave the copper where it began' )
    session.key( 'Escape' )
    session.key( 'Escape' )

if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_modes' ) )

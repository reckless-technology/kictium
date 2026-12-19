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
Tab during Place > Polygon Pour (P G, #298): placement pauses. The Properties panel is titled Polygon Pour and lists Net,
Layer, a Name already filled in and the fill style (Solid, Hatched, None); a large pause symbol sits in the middle of the
canvas. Choosing another Layer there switches the editor's current layer. A click away from the symbol places no corner; a click on the symbol resumes, the symbol goes and the panel is
the board's again, and four corners and a right-click then place a pour as they do without a pause.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the board, and the corners of the pour, on the demo board zoomed to fit
BOARD_REGION = ( 36, 205, 984, 600 )
CORNERS = ( ( 300, 300 ), ( 600, 300 ), ( 600, 500 ), ( 300, 500 ) )
# where the pointer rests while the symbol is looked at, and the bands of its snap guides, masked from comparisons
POINTER = ( 200, 640 )
POINTER_MASKS = ( ( 0, 425, 984, 30 ), ( 150, 0, 30, 600 ) )
# a point in the Layer row's value, relative to the panel's top left: right of the label column, which is as wide as
# the longest label shown
LAYER_VALUE = ( 480, 110 )
# its drop-down arrow
LAYER_ARROW = ( 529, 110 )
# the list under it: its left edge and width, and how far an item is below the row (the second item)
LIST_ITEM_STEP = 51
TOP_ITEM_STEP = 26
# a point in the open list clear of the item's text, and the highlight color of the item for the layer now set
LIST_PROBE_X = 40
LIST_HIGHLIGHT = ( 93, 68, 35 )
# the Appearance panel's arrow beside the current layer, and the rows of top_layer and bottom_layer
ARROW_X = 9
ARROW_COLOR = ( 64, 72, 255 )
TOP_LAYER_ROW_Y = 107
BOTTOM_LAYER_ROW_Y = 127
# the heads-up display, at the board picture's top left
HUD_MASK = ( 0, 0, 400, 130 )


def choose_layer( session, panel, set_item_step, item_step, current_row_y, other_row_y ):
    """
    Choose a layer in the Properties panel's Layer list, the item `item_step` pixels below the row (the layer now set is
    at `set_item_step`), and wait until the
    Appearance panel's arrow, blue, is on that layer's row and off the other's: the layer really changed. The first
    click selects the Layer row and a click on its arrow opens the list, so each click is repeated until the list is on
    the screen, and the item is clicked only then.
    """
    session.click( panel[0] + LAYER_VALUE[0], panel[1] + LAYER_VALUE[1] )
    session.wait_idle( panel )
    is_list_open = False

    for attempt in range( 3 ):
        session.click( panel[0] + LAYER_ARROW[0], panel[1] + LAYER_ARROW[1] )

        # the list is open when its item for the layer now set is drawn highlighted
        try:
            session.wait_for_pixel( panel[0] + LAYER_VALUE[0] + LIST_PROBE_X, panel[1] + LAYER_VALUE[1] + set_item_step,
                                    LIST_HIGHLIGHT, 'the Layer list to open', timeout = 4, tolerance = 8 )
            is_list_open = True
            break
        except harness.CaseFailure:
            pass

    session.check( is_list_open, 'the Layer list opens' )
    session.click( panel[0] + LAYER_VALUE[0], panel[1] + LAYER_VALUE[1] + item_step )
    session.wait_idle( panel )

    session.wait_for_pixel( panel[0] + ARROW_X, panel[1] + current_row_y, ARROW_COLOR,
                            'the chosen layer to become current' )
    session.check( session.pixel( panel[0] + ARROW_X, panel[1] + other_row_y ) != ARROW_COLOR,
                   'the other layer is still the current layer' )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    panel = session.region( 'properties_panel_full' )
    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    symbol = ( canvas_x + canvas_width // 2, canvas_y + canvas_height // 2 )

    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    before = session.capture( 'before', BOARD_REGION )
    board_panel = session.capture( 'board_panel', panel )

    # P G, then Tab: the panel and the pause symbol
    session.key( 'p', 'g' )
    session.wait_input_handled()
    session.move( *POINTER )
    session.key( 'Tab' )
    session.wait_idle( panel )
    session.wait_idle( BOARD_REGION )
    paused = session.capture( 'paused', BOARD_REGION )
    session.check( session.pictures_differ( before, paused, masks = POINTER_MASKS + ( HUD_MASK, ) ),
                   'the pause symbol is on the canvas' )
    session.check( session.pictures_differ( board_panel, session.capture( 'paused_panel_now', panel ) ),
                   'the Properties panel shows the pour' )
    session.check_picture( 'paused_canvas', BOARD_REGION, masks = POINTER_MASKS + ( HUD_MASK, ) )
    session.check_picture( 'paused_panel', panel )

    # choosing another Layer in the panel switches the editor's current layer. The click on the list's item leaves the
    # pointer over the Fill Style row, whose tooltip would come or not by timing, so the pointer goes back to the canvas
    # before the picture
    choose_layer( session, panel, TOP_ITEM_STEP, LIST_ITEM_STEP, BOTTOM_LAYER_ROW_Y, TOP_LAYER_ROW_Y )
    session.move( *POINTER )
    session.wait_idle( panel )
    session.check_picture( 'layer_changed', panel )
    session.wait_idle( BOARD_REGION )

    # with bottom_layer current the board draws differently, so the clicks are compared with the board as it is now
    paused_bottom = session.capture( 'paused_bottom', BOARD_REGION )

    # a click away from the symbol places nothing
    session.click( *CORNERS[0] )
    session.click( *CORNERS[1] )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    after_clicks = session.capture( 'after_clicks', BOARD_REGION )
    session.check( not session.pictures_differ( paused_bottom, after_clicks, masks = POINTER_MASKS + ( HUD_MASK, ) ),
                   'a click away from the pause symbol places no corner' )

    # back to top_layer, so the board resumes as it was before the pause
    choose_layer( session, panel, LIST_ITEM_STEP, TOP_ITEM_STEP, TOP_LAYER_ROW_Y, BOTTOM_LAYER_ROW_Y )
    session.move( *POINTER )

    # a click on the symbol resumes: the symbol and the pour's panel go
    session.click( *symbol )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.wait_idle( panel )
    resumed = session.capture( 'resumed', BOARD_REGION )
    session.check( not session.pictures_differ( before, resumed, masks = POINTER_MASKS + ( HUD_MASK, ) ),
                   'the symbol goes when placement resumes' )
    session.check( not session.pictures_differ( board_panel, session.capture( 'resumed_panel', panel ) ),
                   'the Properties panel is the board\'s again' )

    # and the pour is placed as without a pause
    for corner in CORNERS:
        session.click( *corner )

    session.click( *CORNERS[2], button = 3 )
    session.wait_idle( BOARD_REGION )
    placed = session.capture( 'placed', BOARD_REGION )
    session.check( session.pictures_differ( before, placed, masks = POINTER_MASKS + ( HUD_MASK, ) ),
                   'the pour is on the board' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pour_tab_pause' ) )

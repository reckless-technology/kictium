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
# <http://www.gnu.org/licenses/>.
"""
The layer drawing order (#220) and Highlight (#221).

The tab menu's "Layer Drawing Order..." opens Preferences > PCB Editor > Display Options, where the sixteen layer
classes are listed top first, with Promote, Demote and Default beside them. The list is captured as shipped (Altium's
order) and after Top Overlay is demoted under the signal layers (four Demote clicks); OK redraws the board with the top
silkscreen under the copper, Default and OK put it back (compared with the first picture of the same run), and the saved order is read from
pcbnew's settings after the editor closes. The reordered view is also drawn with the other copper layer active, with
the board flipped, and in high contrast mode, to see that the order holds there.

Highlight is measured by luminance, which is what tells it apart for a viewer who cannot rely on hue: the luminance of
the highlighted layer's pixels against the other layers' before and after.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import layer_tab_menu_steps as steps

# Where the list and its buttons sit in the Preferences dialog, from the dialog's top left corner. The dialog opens
# centered in the 1600x1000 window with no window manager, so the corner is the same every time: (271, 67). The list
# sits at the foot of the page's left column and shows seven rows; its rows are 22 pixels apart.
LIST_REGION = ( 480, 690, 400, 200 )   # the Layer Drawing Order list and its three buttons
LIST_X = 349
FIRST_ROW_Y = 669
ROW_HEIGHT = 22
PROMOTE = ( 546, 674 )
DEMOTE = ( 546, 713 )
DEFAULT = ( 546, 752 )
OK_FROM_RIGHT = 59      # the OK button's center, from the dialog's right and bottom edges
OK_FROM_BOTTOM = 22

# The classes' rows in the shipped order
TOP_OVERLAY = 1
DEMOTIONS = 4        # under Connect Layer, Current Layer and Signal Layers: from row 1 to row 5


def open_preferences( session ):
    steps.open_tab_menu( session )
    steps.choose( session, 'layer_drawing_order' )
    session.wait_for_window( r'Preferences' )
    session.wait_idle()


def dialog_origin( session ):
    """The top left corner of the Preferences dialog"""
    x, y, _, _ = session.window_geometry( session.search_windows( r'Preferences' )[0] )
    return x, y


def click_in_dialog( session, offset ):
    x, y = dialog_origin( session )
    session.click( x + offset[0], y + offset[1] )
    session.wait_idle()


def select_row( session, index ):
    """Select a class by clicking its row, which must be one of the seven that show"""
    session.check( index < 7, 'row %d is below the rows the list shows' % index )
    click_in_dialog( session, ( LIST_X, FIRST_ROW_Y + ROW_HEIGHT * index ) )


def press_ok( session ):
    # The dialog remembers its size, and it is taller the second time it opens, so OK is found from its corner
    dialog = session.search_windows( r'Preferences' )[0]
    x, y, width, height = session.window_geometry( dialog )
    session.click( x + width - OK_FROM_RIGHT, y + height - OK_FROM_BOTTOM )
    harness.wait_for( lambda: not session.search_windows( r'Preferences' ), 30, 'Preferences to close' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    # The board's top left below the heads-up display (its last line names what is under the pointer, which the
    # captures need not share), following the canvas's top edge
    board = harness.CanvasTop( 60, 215, 500, 320 )
    default_picture = session.capture( 'default_order', board )

    # The page as Altium ships the list, and then with the top paste promoted one place, over the signal layers
    open_preferences( session )
    session.check_picture( 'preferences', LIST_REGION )

    # The list shows seven rows and scrolls: the wheel brings the last classes into view
    x, y = dialog_origin( session )
    session.move( x + LIST_X, y + FIRST_ROW_Y + 3 * ROW_HEIGHT )
    session._run( [ 'xdotool', 'click', '--repeat', '8', '--delay', '150', '5' ] )
    session.wait_idle()
    session.check_picture( 'preferences_list_end', LIST_REGION )
    session._run( [ 'xdotool', 'click', '--repeat', '8', '--delay', '150', '4' ] )
    session.wait_idle()
    select_row( session, TOP_OVERLAY )

    for _ in range( DEMOTIONS ):
        click_in_dialog( session, DEMOTE )

    session.check_picture( 'preferences_demoted', LIST_REGION )
    press_ok( session )
    session.wait_for_change( board, default_picture )
    session.check_picture( 'silk_under_copper', board )

    # The order holds with the other copper layer active, flipped, and in the highlight (high contrast) display
    before = session.capture( 'before_back_active', board )
    session.click( *session.position( 'pcbnew', 'bottom_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'back_active', board )

    before = session.capture( 'before_flip', board )
    session.key( 'ctrl+f' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'flipped_back_active', board )

    before = session.capture( 'before_highlight', board )
    steps.open_tab_menu( session, 'bottom_copper_tab' )
    steps.choose( session, 'highlight' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( board, before )
    session.check_picture( 'flipped_highlighted', board )

    # Back to the start: highlight off, not flipped, the top layer active
    steps.open_tab_menu( session, 'bottom_copper_tab' )
    steps.choose( session, 'highlight' )
    session.key( 'ctrl+f' )
    session.click( *session.position( 'pcbnew', 'front_copper_tab' ) )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()
    session.check( session.pictures_differ( session.capture( 'reordered_again', board ), default_picture, threshold = 100 ),
                   'the reordered board draws as the shipped order does' )

    # Default puts the shipped order back, and the board with it
    open_preferences( session )
    click_in_dialog( session, DEFAULT )
    session.check_picture( 'preferences_default', LIST_REGION )
    press_ok( session )
    session.wait_idle()
    session.check( not session.pictures_differ( session.capture( 'default_again', board ), default_picture, threshold = 100 ),
                   'Default does not draw the board as the shipped order did' )

    # A reorder saved with OK is in pcbnew's settings after the editor closes
    open_preferences( session )
    select_row( session, TOP_OVERLAY )

    # one Demote too many, and a Promote to take it back
    for _ in range( DEMOTIONS + 1 ):
        click_in_dialog( session, DEMOTE )

    click_in_dialog( session, PROMOTE )
    press_ok( session )
    session.key( 'ctrl+shift+q' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'the editor to close' )
    saved = session.read_editor_settings( 'pcbnew' )['display']['layer_drawing_order']
    session.check( saved[:7] == [ 'multi_layer', 'bottom_overlay', 'connect_layer', 'current_layer',
                                  'signal_layers', 'top_overlay', 'top_paste' ] and len( saved ) == 16,
                   'the saved order is not the reordered one: %r' % ( saved, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_drawing_order' ) )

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
The center handle of a selected track (#1086), from real presses on route_keys_two's lone straight track, which runs
from (105, 155) to (155, 155) mm with both ends free. A plain 45-degree drag of it keeps both ends and leaves three
segments, none on the old line. A break leaves five: a piece of the old line at each end, two 45-degree joints and
the middle piece.

- **selected** (the left button's default, "drag selected"):
  - selected by a click, the dot is drawn at the track's center;
  - selected by a right-click on the unselected track, for its menu (a hover selection), no dot is drawn;
  - pressed away from the center, the track slides;
  - pressed at the center, it breaks, whether the first motion is square to the track or along it, and no dot is drawn
    during the drag;
  - pressed at the center and held with no movement, nothing changes and the board is not modified.
- **unselected** (the left button set to "drag any item": by default it draws a selection box there instead): a press at
  the center selects the track for the drag, and it slides. Selected by a click, the track shows its dot under this
  setting too.
- **move** (track drag set to Move) and **box** (the left button set to draw a selection box): a selected track shows no
  dot (#1110). A drag of it then moves it whole, or draws a box and leaves the board alone.
- **changed**: with a track selected, each of those two settings is changed in Preferences and changed back, and the
  dot goes and returns with the selection untouched.

Each gesture that changes the board is checked on the saved board, then undone and checked again. A locked track shows
no handle, and a press on it slides it even with its lock overridden; that is ROUTER_TOOL::InlineDrag's `wasLocked`,
reached here only through the lock override dialog, so it is not a case of this suite.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions on route_keys_two's zoomed-to-fit board in the 1600x1000 window (12.8 px a millimeter): a point on
# the long track, as the other cases of this board press it, and the track's center, 130 mm, 20 mm to the right of the
# point's 112.3 mm
TRACK_POINT = ( 300, 811 )
TRACK_CENTER = ( 527, 811 )

# A pixel inside the dot and off the crosshair's two lines, which are drawn at the pointer and a pixel left of it
DOT_PIXEL = ( TRACK_CENTER[0] + 1, TRACK_CENTER[1] - 2 )

# Where the right-click goes: on the track, and right of its center, so that the menu does not cover the dot
MENU_POINT = ( 750, 811 )

# A pull square to the track, past the 8 px drag threshold, and a first motion along it, past the threshold too
PULL = 30
ALONG = 10

BOARD_REGION = ( 150, 740, 760, 160 )
TRACK_Y_MM = 155.0
TRACK_START_MM = ( 105.0, TRACK_Y_MM )
TRACK_END_MM = ( 155.0, TRACK_Y_MM )

# DRAG_ANY of MOUSE_DRAG_ACTION: a drag on an unselected item drags it, where by default it draws a selection box.
# SELECT: a left drag draws a selection box, whatever is selected
DRAG_ANY = -2
SELECT = 0

# MOVE of TRACK_DRAG_ACTION: a drag of a track moves it, where by default the router drags it
TRACK_DRAG_MOVE = 0

# Inside the Preferences dialog, from its top left corner: the two pages, their lists and the OK button
MOUSE_PAGE = ( 101, 74 )
LEFT_DRAG_LIST = ( 655, 265 )
EDITING_PAGE = ( 96, 373 )
TRACK_DRAG_LIST = ( 383, 291 )
OK_BUTTON = ( 969, 711 )


def saved_segments( session ):
    """The ( start, end ) of every segment in the saved board, in millimeters."""
    path = os.path.join( session.project_directory, 'route_keys_two.kicad_pcb' )

    with open( path ) as board_file:
        text = board_file.read()

    segments = []

    for match in re.finditer( r'\(segment\s+\(start ([-\d.]+) ([-\d.]+)\)\s+\(end ([-\d.]+) ([-\d.]+)\)', text ):
        x0, y0, x1, y1 = ( float( value ) for value in match.groups() )
        segments.append( ( ( x0, y0 ), ( x1, y1 ) ) )

    return segments


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*' )
    session.wait_idle( BOARD_REGION )


def is_as_it_was( segments ):
    return segments == [ ( TRACK_START_MM, TRACK_END_MM ) ]


def keeps_both_ends( segments ):
    points = [ point for segment in segments for point in segment ]
    return TRACK_START_MM in points and TRACK_END_MM in points


def on_old_line( segments ):
    return [ segment for segment in segments if segment[0][1] == TRACK_Y_MM and segment[1][1] == TRACK_Y_MM ]


def is_slid( segments ):
    """A plain 45-degree drag: three segments, both ends kept, and nothing left on the old line."""
    return len( segments ) == 3 and keeps_both_ends( segments ) and not on_old_line( segments )


def is_broken( segments ):
    """A break: five segments, and a piece of the old line left at each end."""
    pieces = on_old_line( segments )
    return len( segments ) == 5 and len( pieces ) == 2 and keeps_both_ends( pieces )


def undo_and_check( session, what ):
    """Undo the gesture, save, and check the track is back where it was."""
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    save( session )
    session.check( is_as_it_was( saved_segments( session ) ), 'undoing %s did not put the track back' % what )


def deselect( session ):
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )


def select( session ):
    session.click( *TRACK_POINT )
    session.wait_idle( BOARD_REGION )


def press( session ):
    """Press the left button where the pointer is, and hold it."""
    session._run( [ 'xdotool', 'mousedown', '1' ] )
    session.wait_input_handled()
    session.wait_editor_quiet()


def release( session ):
    session._run( [ 'xdotool', 'mouseup', '1' ] )
    session.wait_editor_quiet()


def is_white( color ):
    return min( color ) >= 230


def pull( session, start, points, what ):
    """
    Press at `start`, move through `points` with the button held, check that no dot is drawn during the drag, and
    release. The first point starts the drag, so it is past the drag threshold; the drag follows the later ones.
    """
    session.move( *start )
    session.wait_editor_quiet()

    try:
        press( session )

        for point in points:
            session.move( *point )
            session.wait_input_handled()
            session.wait_editor_quiet()

        # The editor asks the X server whether the button is still down when it handles a move, so a release that comes
        # before it has handled the moves turns the drag into a click
        session.wait_idle( equal_captures = 2, interval = 0.3 )
        dragging = session.pixel( *DOT_PIXEL )
    finally:
        release( session )

    session.wait_idle( BOARD_REGION )
    session.check( not is_white( dragging ), 'a dot was drawn during %s: %s' % ( what, dragging ) )


def square_pull( point ):
    """The motions of a pull square to the track from `point`: two, so that the drag starts and then moves."""
    return [ ( point[0], point[1] + PULL // 2 ), ( point[0], point[1] + PULL ) ]


def check_gesture( session, start, points, is_expected, what, expected ):
    """Pull, save, check the saved board's shape, and undo."""
    pull( session, start, points, what )
    save( session )
    segments = saved_segments( session )
    session.check( is_expected( segments ), '%s did not %s: %s' % ( what, expected, segments ) )
    undo_and_check( session, what )
    deselect( session )


def check_dot( session, is_expected, when ):
    """The pointer rested at the selected track's center, check that the dot is drawn there, or is not."""
    session.move( *TRACK_CENTER )
    session.wait_idle( BOARD_REGION )
    dot = session.pixel( *DOT_PIXEL )
    session.check( is_white( dot ) == is_expected,
                   '%s %s: %s' % ( 'no dot drawn' if is_expected else 'a dot drawn', when, dot ) )


def choose_in_preferences( session, page, choice_list, key ):
    """Open Preferences, step `choice_list` on `page` one entry with `key` (Up or Down), and press OK."""
    session.key( 't', 'p' )
    dialog = session.wait_for_window( r'^Preferences' )
    session.wait_idle()
    x, y = session.window_geometry( dialog )[:2]
    session.click( x + page[0], y + page[1] )
    session.wait_idle()
    session.click( x + choice_list[0], y + choice_list[1] )
    session.wait_idle()
    session._run( [ 'xdotool', 'key', key, 'Return' ] )
    session.wait_idle()
    session.click( x + OK_BUTTON[0], y + OK_BUTTON[1] )
    harness.wait_for( lambda: not session.search_windows( r'^Preferences' ), 15, 'the dialog to close' )
    session.wait_idle()


def selected_case( session ):
    # Selected by a click, the dot is drawn at the track's center
    select( session )
    check_dot( session, True, 'at the center of the selected track' )
    deselect( session )

    # Selected by a right-click for its menu, a hover selection: no dot
    session.move( *MENU_POINT )
    session.wait_editor_quiet()
    session.click( *MENU_POINT, button = 3 )
    session.wait_idle()
    dot = session.pixel( *DOT_PIXEL )
    deselect( session )
    session.check( not is_white( dot ), 'a dot was drawn for a right-click hover selection: %s' % ( dot, ) )
    deselect( session )

    select( session )
    check_gesture( session, TRACK_POINT, square_pull( TRACK_POINT ), is_slid,
                   'a press away from the center of a selected track', 'slide it' )

    select( session )
    check_gesture( session, TRACK_CENTER, square_pull( TRACK_CENTER ), is_broken,
                   'a press at the center of a selected track, pulled square to it,', 'break it' )

    select( session )
    check_gesture( session, TRACK_CENTER,
                   [ ( TRACK_CENTER[0] + ALONG, TRACK_CENTER[1] ),
                     ( TRACK_CENTER[0] + ALONG, TRACK_CENTER[1] + PULL ) ],
                   is_broken, 'a press at the center of a selected track, pulled first along it,', 'break it' )

    # Pressed at the center and held with no movement: nothing changes, and the board is not modified
    select( session )
    session.move( *TRACK_CENTER )
    session.wait_editor_quiet()

    try:
        press( session )
    finally:
        release( session )

    session.wait_idle( BOARD_REGION )
    session.check( not session.window_title().startswith( '*' ),
                   'a press held still at the center of a selected track modified the board' )
    deselect( session )
    save( session )
    segments = saved_segments( session )
    session.check( is_as_it_was( segments ),
                   'a press held still at the center of a selected track changed it: %s' % ( segments, ) )


def move_case( session ):
    select( session )
    check_dot( session, False, 'with track drag set to Move' )
    check_gesture( session, TRACK_CENTER, square_pull( TRACK_CENTER ),
                   lambda segments: len( segments ) == 1 and not is_as_it_was( segments ),
                   'a press at the center of a selected track with track drag set to Move', 'move it whole' )


def box_case( session ):
    select( session )
    check_dot( session, False, 'with the left button drawing a selection box' )
    check_gesture( session, TRACK_CENTER, square_pull( TRACK_CENTER ), is_as_it_was,
                   'a press at the center of a selected track with the left button drawing a box', 'leave it alone' )


def changed_case( session ):
    select( session )
    check_dot( session, True, 'at the start' )

    # The list is Move, Drag (45 degree mode), Drag (free angle)
    choose_in_preferences( session, EDITING_PAGE, TRACK_DRAG_LIST, 'Up' )
    session.check( session.read_editor_settings( 'pcb' )['editing']['track_drag_action'] == TRACK_DRAG_MOVE,
                   'track drag is not set to Move' )
    check_dot( session, False, 'once track drag was set to Move' )
    choose_in_preferences( session, EDITING_PAGE, TRACK_DRAG_LIST, 'Down' )
    check_dot( session, True, 'once track drag was set back' )

    # The list is Draw selection rectangle, Drag selected objects, Drag any object
    choose_in_preferences( session, MOUSE_PAGE, LEFT_DRAG_LIST, 'Up' )
    session.check( session.read_common_settings()['input']['mouse_left'] == SELECT,
                   'the left button is not set to draw a selection box' )
    check_dot( session, False, 'once the left button was set to draw a box' )
    choose_in_preferences( session, MOUSE_PAGE, LEFT_DRAG_LIST, 'Down' )
    check_dot( session, True, 'once the left button was set back' )


def unselected_case( session ):
    select( session )
    check_dot( session, True, 'at the center of a track selected under "drag any item"' )
    deselect( session )
    check_gesture( session, TRACK_CENTER, square_pull( TRACK_CENTER ), is_slid,
                   'a press at the center of an unselected track', 'slide it' )


def case( session, arguments ):
    # A press held still for longer than this is a long press, which opens the clarification menu (#905)
    session.advanced_settings['DisambiguationTime'] = 10000
    extra_common = None
    extra_editor = None

    if arguments.scenario == 'unselected':
        extra_common = { 'input': { 'mouse_left': DRAG_ANY } }
    elif arguments.scenario == 'box':
        extra_common = { 'input': { 'mouse_left': SELECT } }
    elif arguments.scenario == 'move':
        extra_editor = { 'editing': { 'track_drag_action': TRACK_DRAG_MOVE } }

    session.start_editor( 'pcb', project_file = 'route_keys_two.kicad_pcb', extra_common = extra_common,
                          extra_editor = extra_editor )
    session.move( 800, 500 )
    save( session )
    session.check( is_as_it_was( saved_segments( session ) ), 'the test board is not as this case expects' )

    cases = { 'selected': selected_case, 'unselected': unselected_case, 'move': move_case, 'box': box_case,
              'changed': changed_case }
    cases[arguments.scenario]( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'route_center_break',
                                lambda parser: parser.add_argument( '--scenario', required = True,
                                                                    choices = [ 'selected', 'unselected', 'move', 'box',
                                                                    'changed' ] ),
                                demo = 'route_keys_two' ) )

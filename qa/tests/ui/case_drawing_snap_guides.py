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
A drawing tool that stays active after it finishes or abandons an item leaves no snap guides behind (#792; #788 was the
pour).

The pointer rests on the item's last point while the editor goes quiet, and then moves away, as case_polygon_pour_escape
does for a pour. A tool that is sent the tool's own housekeeping (the preview refresh a tool posts as it starts for the
next item, the "cleared" message, the ratsnest action) and snaps for it hovers that last point again, and the guides it
puts back stay on the board after the pointer has left. Each tool is a scenario (--tool), and --how says how the item
is left: finished (the item is made), abandoned (Esc), or with its last point taken back (Backspace).

For a finished or abandoned item the board is compared with the board after the tool is left (Esc), which clears every
guide the tool holds; the item and its selection handles are masked, and so are the pointer's own guides at its
resting place. For a point taken back the tool goes on with the item it has, so the same steps are run twice, with the
pointer on the last point when Backspace is pressed and then with the pointer already away from it, and the two
pictures must be the same. No reference picture is needed.

Registered in CMakeLists.txt: the line, which is drawn by the shape loop of DRAWING_TOOL (drawShape), the reference
image, and the text, each finished and abandoned; the line and the image left guides before #792 and #796, and the text
did not (#792). The text timed out waiting for the screen to settle until the case gave its dialog time to take the
keys (#797). The other scenarios are what the
loops of DRAWING_TOOL were checked with, and stay for the next one: run them with --tool and --how.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_polygon_pour_tab_pause import BOARD_REGION, HUD_MASK, POINTER, POINTER_MASKS

# corners on the demo board zoomed to fit
FIRST = ( 300, 300 )
SECOND = ( 600, 300 )
THIRD = ( 600, 500 )

# The item and its selection handles, in board-picture coordinates: leaving the tool deselects the item, and what the
# comparison looks for is a guide, which runs on across the board from the item's points. A barcode is square, and
# centered on its point
MARGIN = 40
BARCODE_MARGIN = 170
# the image's selection handles reach further above its point than the line's, its icon being larger
IMAGE_MARGIN = 60
MARGINS = { 'barcode': BARCODE_MARGIN, 'image': IMAGE_MARGIN }


def item_mask( margin ):
    return ( FIRST[0] - BOARD_REGION[0] - margin, FIRST[1] - BOARD_REGION[1] - margin,
             THIRD[0] - FIRST[0] + 2 * margin, THIRD[1] - FIRST[1] + 2 * margin )


def start_tool( session, *keys ):
    """The pointer is on the item's first point when the tool starts, so the key that starts the tool sets it."""
    session.move( *FIRST )
    session.key( *keys )


# Each tool is its keys, what it takes to draw one item as the pointer's stops ( click, double_click or move, point ) or
# a dialog the tool shows ( 'dialog' or 'file', None ), and how many of the steps leave the item unfinished: the step
# after them finishes it
TOOLS = {
    'line': ( ( 'p', 'l' ), ( ( 'click', SECOND ), ( 'double_click', THIRD ) ), 1 ),
    'rectangle': ( ( 'p', 'f' ), ( ( 'move', THIRD ), ( 'click', THIRD ) ), 1 ),
    'circle': ( ( 'p', 'a', 'u' ), ( ( 'move', SECOND ), ( 'click', SECOND ) ), 1 ),
    'arc': ( ( 'p', 'a', 'a' ), ( ( 'click', SECOND ), ( 'click', THIRD ) ), 1 ),
    'dimension': ( ( 'p', 'd', 'l' ), ( ( 'click', SECOND ), ( 'click', THIRD ) ), 1 ),
    'pour': ( ( 'p', 'g' ), ( ( 'click', FIRST ), ( 'click', SECOND ), ( 'click', THIRD ) ), 2 ),
    # the text is asked for as the tool starts, and then follows the pointer until a click places it
    'text': ( ( 'p', 's' ), ( ( 'dialog', None ), ( 'move', SECOND ), ( 'click', SECOND ) ), 2 ),
    # the barcode is placed where the tool starts, as the dialog that asks for it is accepted
    'barcode': ( ( 'p', 'b', 'c' ), ( ( 'dialog', None ), ), 0 ),
    # the image is asked for as the tool starts, and then follows the pointer until a click places it. It left the
    # guides of every point it was snapped to on the board until the tool exited (#796): its grid lives as long as the
    # tool, so they are cleared when the image is placed or abandoned
    'image': ( ( 'p', 'b', 'i' ), ( ( 'file', None ), ( 'move', SECOND ), ( 'click', SECOND ) ), 2 ),
    # the table is asked for after its second corner
    'table': ( ( 'p', 'b', 't' ), ( ( 'move', SECOND ), ( 'click', SECOND ), ( 'dialog', None ) ), 1 ),
}

# how the item is left: finished, abandoned with Esc, or with its last point taken back (Backspace)
HOWS = ( 'finish', 'abandon', 'backspace' )


# a picture of the source tree, for the reference image
IMAGE_FILE = os.path.join( 'resources', 'bitmaps_png', 'png', 'icon_kicad_48.png' )


def do_step( session, step ):
    action, point = step

    if action == 'move':
        session.move( *point )
        session.wait_editor_quiet()
    elif action == 'click':
        session.click( *point )
    elif action == 'double_click':
        session.double_click( *point )
        session.wait_editor_quiet()
    elif action == 'file':
        session.wait_for_window( 'Choose Image' )
        session.key( 'ctrl+l', refocus = False )
        session.wait_editor_quiet()
        session._run( [ 'xdotool', 'type', '--delay', '20', os.path.join( session.source_dir, IMAGE_FILE ) ] )
        session.key( 'Return', refocus = False )
        session.wait_editor_quiet()
    else:
        # a dialog the tool has opened: some text for it, and Ctrl+Enter accepts it, leaving the pointer where it is.
        # The dialog is a window before its text field has the keyboard, and a key sent in between is lost (#797): on a
        # loaded machine the text was then empty, the dialog closed without an item, and the click that was meant to
        # place the text asked for another, whose caret blinks for as long as the dialog is open. The editor is quiet
        # once the dialog has been set up
        session.wait_for_window( r'(Text|Barcode|Table) Properties' )
        session.wait_editor_quiet()
        session.key( 'A', refocus = False )
        session.key( 'ctrl+Return', refocus = False )
        session.wait_editor_quiet()


def leave_tool( session ):
    """Esc abandons an item in progress and, when none is, leaves the tool; the tool's snap guides go with it."""
    for attempt in range( 2 ):
        session.key( 'Escape' )
        session.wait_editor_quiet()


def case( session, arguments ):
    session.start_editor( 'pcb' )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )

    masks = POINTER_MASKS + ( HUD_MASK, item_mask( MARGINS.get( arguments.tool, MARGIN ) ) )
    keys, steps, unfinished = TOOLS[ arguments.tool ]

    if arguments.how == 'backspace':
        # The tool goes on with the item it has, so no picture of the tool left is to be had. Backspace is pressed with
        # the pointer on the last point, and again, as the control, with the pointer already away from it: the same
        # item is left, and the pictures differ only where a guide put back by the first has stayed
        pictures = []

        for is_pointer_resting in ( True, False ):
            start_tool( session, *keys )

            for step in steps[ : unfinished ]:
                do_step( session, step )

            if not is_pointer_resting:
                session.move( *POINTER )
                session.wait_editor_quiet()

            session.key( 'BackSpace' )
            session.wait_editor_quiet()
            session.move( *POINTER )
            session.wait_idle( BOARD_REGION )
            pictures.append( session.capture( 'resting' if is_pointer_resting else 'away', BOARD_REGION ) )
            leave_tool( session )

        session.check( not session.pictures_differ( pictures[ 0 ], pictures[ 1 ], masks = masks ),
                       'the %s tool left no snap guides on the board after a point was taken back' % arguments.tool )
        return

    start_tool( session, *keys )

    if arguments.how == 'finish':
        for step in steps:
            do_step( session, step )

        if arguments.tool == 'pour':
            session.key( 'Escape' )
    else:
        for step in steps[ : unfinished ]:
            do_step( session, step )

        session.key( 'Escape' )

    # the pointer rests on the last point until the editor has finished with what the tool is sent as the item is made
    session.wait_editor_quiet()
    session.check( session.find_window( r'(Text|Barcode|Table) Properties' ) is None,
                   'the %s tool has asked for nothing more than the one item' % arguments.tool )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    placed = session.capture( 'placed', BOARD_REGION )

    # leaving the tool takes every guide it holds away: the board is then what it shows with none
    session.key( 'Escape' )
    session.wait_editor_quiet()
    session.wiggle( POINTER )
    session.wait_idle( BOARD_REGION )
    left = session.capture( 'left', BOARD_REGION )
    session.check( not session.pictures_differ( placed, left, masks = masks ),
                   'the %s tool left no snap guides on the board after the item was %s'
                   % ( arguments.tool, arguments.how ) )


def extra_arguments( parser ):
    parser.add_argument( '--tool', required = True, choices = sorted( TOOLS ) )
    parser.add_argument( '--how', required = True, choices = HOWS )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'drawing_snap_guides', extra_arguments ) )

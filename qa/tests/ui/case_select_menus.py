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
Edit > Select and Edit > DeSelect in pcbnew (#237). The S and X keys open the two menus at the pointer after the hint
delay (both popups are captured). On the demo board, E S Y selects everything on the active layer and E E A (Altium's
path to DeSelect All) clears it; E S F selects the free objects and E S G the pads off the grid. With everything selected,
E E O followed by two clicks deselects what lies outside the rectangle between them, E E I what is inside one and X E
what is inside a lasso dragged with the button down; E S L and two clicks select what the line touches. Ctrl+H prompts
for an object, a click selects the copper connected to it, a second click adds to it, and Esc (or a right click) ends
the command with the selection kept; the next click selects as usual. What is compared is the Messages panel's list of
what is selected, and the Properties panel.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The selection summary at the left of the bottom panel: what is selected, and for one net its length and area
SUMMARY = ( 0, 938, 1000, 40 )

# Two corners that frame the top left of the board, and a track and a pour for Ctrl+H
CORNER_ONE = ( 100, 250 )
CORNER_TWO = ( 500, 500 )
TRACK_POINT = ( 783, 330 )
POUR_POINT = ( 500, 740 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_idle()

    idle = session.capture( 'idle', SUMMARY )
    properties = session.region( 'properties' )
    tool_message = session.region( 'pcbnew_tool_message' )

    def popup_of( key, name ):
        """Type one key, wait for the menu it opens at the pointer to be drawn, capture it, and close it."""
        before = { window[0] for window in session.mapped_windows() }
        session.key( key )

        def menu_windows():
            return [ window for window in session.mapped_windows()
                     if window[0] not in before and window[4] > 100 and window[5] > 100 ]

        popup = harness.wait_for( menu_windows, 10, 'the %s menu' % name )
        session.wait_idle( None )
        session.check_picture( name, ( popup[0][2], popup[0][3], popup[0][4], popup[0][5] ) )
        session.key( 'Escape' )
        harness.wait_for( lambda: not menu_windows(), 10, 'the %s menu to close' % name )

    popup_of( 's', 'select_menu' )
    popup_of( 'x', 'deselect_menu' )

    # E S Y: everything on the active layer; E E A clears it, as the key path through Edit > DeSelect
    session.key( 'e', 's', 'y' )
    session.wait_idle( SUMMARY )
    session.check_picture( 'all_on_layer', SUMMARY )

    session.key( 'e', 'e', 'a' )
    session.wait_idle( SUMMARY )
    session.check( not session.pictures_differ( idle, session.capture( 'cleared', SUMMARY ) ),
                   'E E A did not clear the selection' )

    session.key( 'e', 's', 'f' )
    session.wait_idle( SUMMARY )
    session.check_picture( 'free_objects', SUMMARY )

    session.key( 'e', 'e', 'f' )
    session.wait_idle( SUMMARY )
    session.check( not session.pictures_differ( idle, session.capture( 'free_cleared', SUMMARY ) ),
                   'E E F did not deselect the free objects' )

    session.key( 'e', 's', 'g' )
    session.wait_idle( SUMMARY )
    session.check_picture( 'off_grid_pads', SUMMARY )
    session.key( 'e', 'e', 'a' )
    session.wait_idle( SUMMARY )

    # With everything selected, a rectangle of two clicks deselects what is inside it, and what is outside
    session.key( 'e', 's', 'a' )
    session.wait_idle( SUMMARY )
    everything = session.capture( 'everything', SUMMARY )

    session.key( 'e', 'e', 'i' )
    session.wait_idle( tool_message )
    session.check_picture( 'area_prompt', tool_message )
    session.click( *CORNER_ONE )
    session.wait_idle( tool_message )
    session.check_picture( 'area_second_prompt', tool_message )
    session.click( *CORNER_TWO )
    session.wait_idle( SUMMARY )
    session.check_picture( 'inside_deselected', SUMMARY )
    inside = session.capture( 'inside', SUMMARY )
    session.check( session.pictures_differ( everything, inside ), 'deselecting inside an area changed nothing' )

    session.key( 'e', 's', 'a' )
    session.wait_idle( SUMMARY )
    session.key( 'e', 'e', 'o' )
    session.click( *CORNER_ONE )
    session.click( *CORNER_TWO )
    session.wait_idle( SUMMARY )
    session.check_picture( 'outside_deselected', SUMMARY )
    session.check( session.pictures_differ( inside, session.capture( 'outside', SUMMARY ) ),
                   'deselecting outside an area left what deselecting inside it leaves' )

    # a right click ends the command with nothing changed
    before = session.capture( 'before_cancel', SUMMARY )
    session.key( 'x', 'r' )
    session.click( *CORNER_ONE )
    session.click( *CORNER_TWO, button = 3 )
    session.wait_idle( SUMMARY )
    session.check( not session.pictures_differ( before, session.capture( 'after_cancel', SUMMARY ) ),
                   'a right click in the middle of an area changed the selection' )

    # a lasso is dragged with the button down: what is wholly inside it is deselected
    session.key( 'e', 'e', 'a' )
    session.key( 'e', 's', 'a' )
    session.wait_idle( SUMMARY )
    everything_again = session.capture( 'everything_again', SUMMARY )
    session.key( 'x', 'e' )
    session.wait_idle( tool_message )
    session.move( 100, 250 )
    session.wait_editor_quiet()
    session._run( [ 'xdotool', 'mousedown', '1' ] )

    for point in ( ( 100, 250 ), ( 500, 250 ), ( 500, 500 ), ( 100, 500 ), ( 100, 260 ) ):
        session.move( *point )
        session.wait_editor_quiet()

    session._run( [ 'xdotool', 'mouseup', '1' ] )
    session.wait_idle( SUMMARY )
    session.check_picture( 'lasso_deselected', SUMMARY )
    session.check( session.pictures_differ( everything_again, session.capture( 'lassoed', SUMMARY ) ),
                   'a lasso deselect changed nothing' )

    # E S L and two clicks select what the line touches
    session.key( 'e', 'e', 'a' )
    session.key( 'e', 's', 'l' )
    session.click( 100, 600 )
    session.click( 500, 600 )
    session.wait_idle( SUMMARY )
    session.check_picture( 'touching_line', SUMMARY )
    session.key( 'e', 'e', 'a' )
    session.wait_idle( SUMMARY )

    # Ctrl+H asks for an object and keeps asking: a track, then the pour, both selected afterwards
    session.key( 'ctrl+h' )
    session.wait_idle( tool_message )
    session.check_picture( 'copper_prompt', tool_message )

    session.click( *TRACK_POINT )
    session.wait_idle( SUMMARY )
    session.check_picture( 'copper_first', SUMMARY )
    first = session.capture( 'first', properties )

    session.click( *POUR_POINT )
    session.wait_idle( SUMMARY )
    session.check_picture( 'copper_second', SUMMARY )
    second = session.capture( 'second', properties )
    session.check( session.pictures_differ( first, second ), 'the second pick did not add to the selection' )
    session.check_picture( 'copper_still_asking', tool_message )

    # Esc ends it and keeps the selection
    session.key( 'Escape' )
    session.wait_idle( tool_message )
    session.check_picture( 'copper_ended', tool_message )
    session.check( not session.pictures_differ( second, session.capture( 'kept', properties ) ),
                   'Esc at the end of Select Connected Copper changed the selection' )

    # the next click selects as usual, so the command is over
    session.click( 500, 430 )
    session.wait_idle( properties )
    session.check( session.pictures_differ( second, session.capture( 'plain_click', properties ) ),
                   'a click after the command did not select' )

    # a right click ends it too, and keeps what was picked
    session.key( 'ctrl+h' )
    session.wait_idle( tool_message )
    session.click( *TRACK_POINT )
    session.wait_idle( properties )
    picked = session.capture( 'picked', properties )
    before_windows = { window[0] for window in session.mapped_windows() }
    session.click( 996, 420, button = 3 )
    session.wait_idle( properties )
    session.check( not session.pictures_differ( picked, session.capture( 'picked_kept', properties ) ),
                   'a right click at the end of Select Connected Copper changed the selection' )
    session.check( not [ window for window in session.mapped_windows()
                         if window[0] not in before_windows and window[4] > 100 and window[5] > 100 ],
                   'a right click at the end of Select Connected Copper opened a menu' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'select_menus' ) )

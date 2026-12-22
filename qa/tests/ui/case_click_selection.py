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
Click selection in the PCB editor (#233): a click takes the active layer's item first, repeated clicks at one spot step
down through the items under it with no menu, and Shift+click toggles. On the demo board a spot over the ground pour
(B.Cu) also holds a piece of top silkscreen text, which belongs to a part: a part's primitives are locked to it, so a
click on them selects the part. With the B.Cu tab active a click selects the pour, a second click the part, a third
wraps to the pour. A right click there opens the menu for the pour every time and leaves the left clicks' turn as it
was (#1010). With the F.Cu tab active the first click takes the part, since nothing there is on F.Cu. Shift+click
on the selected part takes it out of the selection and again puts it back; Shift+click on another part adds it.
The Properties panel is what is compared.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# a point over the ground pour that also lies on a piece of top silkscreen text
OVERLAP_POINT = ( 600, 300 )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    properties = session.region( 'properties' )

    def click_and_settle( point, modifier = None ):
        session.click( *point, modifier = modifier )
        session.wait_idle( properties )

    def right_click_and_capture( name ):
        """Right-click the spot, return the Properties panel as it is while the menu is open, and select nothing."""
        known = [ window[0] for window in session.mapped_windows() ]
        session.click( *OVERLAP_POINT, button = 3 )
        session.wait_for_popup( known )
        session.wait_idle( properties )
        picture = session.capture( name, properties )
        session.key( 'Escape', refocus = False )
        session.wait_for_popup_gone( known )
        select_nothing()
        return picture

    def select_nothing():
        # a right click keeps a selection that is there, so it proves something only when nothing is selected
        session.key( 'Escape' )
        session.wait_idle( properties )
        session.check( not session.pictures_differ( nothing, session.capture( 'deselected', properties ) ),
                       'Escape did not empty the selection' )

    nothing = session.capture( 'nothing', properties )

    # B.Cu active: the pour (the active layer's item) first, then the part, then back to the pour
    session.click( *session.position( 'pcb', 'bottom_copper_tab' ) )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()

    click_and_settle( OVERLAP_POINT )
    session.check_picture( 'bottom_first_click', properties )
    first = session.capture( 'first', properties )

    click_and_settle( OVERLAP_POINT )
    session.check_picture( 'bottom_second_click', properties )
    second = session.capture( 'second', properties )
    session.check( session.pictures_differ( first, second ), 'a second click at the same spot did not select another item' )

    click_and_settle( OVERLAP_POINT )
    third = session.capture( 'third', properties )
    session.check( not session.pictures_differ( first, third ), 'the third click did not wrap back to the first item' )

    # A right click takes the pour each time, though the next left click is due to take the part, and still does
    select_nothing()
    first_menu = right_click_and_capture( 'first_menu' )
    session.check( not session.pictures_differ( first, first_menu ), 'a right click did not take the first item' )
    second_menu = right_click_and_capture( 'second_menu' )
    session.check( not session.pictures_differ( first, second_menu ),
                   'a second right click at the same spot did not take the first item' )

    click_and_settle( OVERLAP_POINT )
    fourth = session.capture( 'fourth', properties )
    session.check( not session.pictures_differ( second, fourth ), 'the right clicks changed what a left click selects' )

    # F.Cu active: nothing there is on F.Cu, so the kinds decide and the part comes before the pour
    session.click( *session.position( 'pcb', 'front_copper_tab' ) )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()

    click_and_settle( OVERLAP_POINT )
    session.check_picture( 'top_first_click', properties )
    top_first = session.capture( 'top_first', properties )
    session.check( session.pictures_differ( first, top_first ), 'the active layer did not change what a click selects' )
    session.check( not session.pictures_differ( second, top_first ), 'the F.Cu click did not take the part first' )

    # Shift+click toggles the item in and out of the selection, and does not cycle
    click_and_settle( OVERLAP_POINT, modifier = 'shift' )
    session.check_picture( 'shift_toggled_out', properties )
    click_and_settle( OVERLAP_POINT, modifier = 'shift' )
    toggled_back = session.capture( 'toggled_back', properties )
    session.check( not session.pictures_differ( top_first, toggled_back ), 'Shift+click did not toggle the item back in' )

    # Shift+click on a part adds it to the selection
    click_and_settle( session.position( 'pcb', 'footprint_click' ), modifier = 'shift' )
    session.check_picture( 'shift_added', properties )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'click_selection' ) )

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
The PCB Library panel's Mask and the footprint chosen in it (#863). A footprint the Mask hides is no longer chosen, so
Delete and Edit, which act on the chosen footprint, are off: RV2X4 is chosen, the Mask TO* hides it, the two buttons
are drawn otherwise than while RV2X4 was chosen, and a click on Delete and one on Edit open no window and leave RV2X4
in the library. Then, with the Mask cleared and RV2X4 chosen again, the buttons are drawn as at first, and the same
click on Delete asks its question, which shows the clicks land on the button; Escape answers it, and RV2X4 stays.

The harness reads no control's enabled state, so the buttons' state is read from their pixels: the faces of Delete and
Edit, labels included, compared between captures of this run, with the pointer away from them. The panel's pictures,
masked and cleared, are the footprint_editor_panel case's.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor

# Where the pointer goes after a click, so no tool tip or hover is over the buttons: the canvas, right of the panel
POINTER_REST = ( 800, 500 )

# The faces of Delete and Edit inside their borders, label included (PANEL_BUTTONS holds their centers)
BUTTON_FACES = { 'delete': ( 132, 686, 40, 16 ), 'edit': ( 196, 686, 40, 16 ) }


def new_windows( session, before ):
    """The windows mapped that are not among before (a set of ids) and are larger than a tool tip: a question."""
    return [ window for window in session.mapped_windows()
             if window[0] not in before and window[4] > 100 and window[5] > 60 ]


def button_faces( session, name ):
    """Delete's and Edit's faces as they are drawn now."""
    return { button: session.capture( '%s_%s_taken' % ( name, button ), face )
             for button, face in BUTTON_FACES.items() }


def click_and_settle( session, point ):
    session.click( *point )
    session.move( *POINTER_REST )
    session.wait_idle()


def case( session, arguments ):
    editor.open_footprint_editor( session )

    library = os.path.join( session.project_directory, 'libs', 'pic_programmer_fp.pretty' )
    hidden = os.path.join( library, 'RV2X4.kicad_mod' )
    session.check( os.path.exists( hidden ), 'the demo library has no RV2X4' )

    # RV2X4 chosen, with Delete and Edit on; then hidden by the Mask, and the two are drawn otherwise: off
    click_and_settle( session, editor.FOOTPRINT_ROWS['RV2X4'] )
    enabled = button_faces( session, 'enabled' )

    click_and_settle( session, editor.PANEL_MASK_BOX )
    session.key( 'T', 'O', 'asterisk' )
    click_and_settle( session, editor.PANEL_APPLY )
    masked = button_faces( session, 'masked' )

    for button in BUTTON_FACES:
        session.check( session.pictures_differ( enabled[button], masked[button] ),
                       '%s is drawn as it was with RV2X4 chosen, after the Mask hid RV2X4' % button )

    # Delete and Edit do nothing for a footprint the list does not show
    for button in ( 'delete', 'edit' ):
        before = { window[0] for window in session.mapped_windows() }
        click_and_settle( session, editor.PANEL_BUTTONS[button] )
        opened = new_windows( session, before )
        session.check( not opened, '%s opened %s for RV2X4, which the Mask hides' % ( button, opened ) )

    session.check( os.path.exists( hidden ), 'Delete removed RV2X4, which the Mask hides' )

    # The control: listed and chosen again, RV2X4 is what Delete asks about. Escape answers no
    click_and_settle( session, editor.PANEL_CLEAR )
    click_and_settle( session, editor.FOOTPRINT_ROWS['RV2X4'] )
    chosen_again = button_faces( session, 'chosen_again' )

    for button in BUTTON_FACES:
        session.check( not session.pictures_differ( enabled[button], chosen_again[button] ),
                       '%s is not drawn as at first with RV2X4 chosen again' % button )

    before = { window[0] for window in session.mapped_windows() }
    session.click( *editor.PANEL_BUTTONS['delete'] )
    asked = harness.wait_for( lambda: new_windows( session, before ), 30, 'the question Delete asks' )
    session.wait_idle()
    session.key( 'Escape', window = asked[0][0] )
    harness.wait_for( lambda: not new_windows( session, before ), 30, 'the question to close' )
    session.wait_idle()

    session.check( os.path.exists( hidden ), 'RV2X4 was deleted although the question was answered no' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pcb_library_mask_choice' ) )

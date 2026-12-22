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
A letter and a Ctrl chord typed with a check box focused reach the editor's tools (#1035, for the key router of #917),
pinned as main has them today. A check box uses neither, so the tool dispatcher takes them
(`CONTROL_TRAITS::doesPassLettersAndChords`), though it leaves a check box its other keys.

In the footprint editor, with the Zoom check box of the PCB Library panel focused by a click:

- Ctrl+D (`showAppearanceObjects`, in `common/interaction/default.hotkeys`) shows the Appearance panel's Objects tab.
- L (`showAppearanceLayers`) shows its Layers tab again.

No menu holds either key, so only the dispatcher can deliver them. The check box is clicked again before the second key,
because showing a tab gives the canvas the focus. The pointer rests off the canvas while the keys are typed. The
Appearance panel is compared by pixels between captures of this run: there is no reference picture.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor
from ui_common.symbol_editor import POINTER_REST

# The Appearance panel's tabs and the first rows below them
APPEARANCE_TOP = ( 1060, 105, 240, 200 )

# The Zoom check box in the PCB Library panel, and its box, which shows the click
ZOOM_CHECK_BOX = ( 180, 455 )
ZOOM_BOX = ( 170, 445, 20, 20 )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    def settled( name, region ):
        session.wait_input_handled()
        return session.capture( name, region )

    def click_check_box( name ):
        before = session.capture( name, ZOOM_BOX )
        session.click( *ZOOM_CHECK_BOX )
        session.move( *POINTER_REST )
        session.wait_for_change( ZOOM_BOX, before )
        session.wait_idle()

    # A Ctrl chord: the Objects tab in place of the Layers tab, which the panel opens with
    click_check_box( 'box_before_chord' )
    layers = settled( 'layers_tab', APPEARANCE_TOP )
    session.key( 'ctrl+d', refocus = False )
    session.wait_for_change( APPEARANCE_TOP, layers )
    session.wait_idle()

    # A letter: the Layers tab again
    click_check_box( 'box_before_letter' )
    objects = settled( 'objects_tab', APPEARANCE_TOP )
    session.key( 'l', refocus = False )
    session.wait_for_change( APPEARANCE_TOP, objects )
    session.check( not session.pictures_differ( layers, settled( 'layers_tab_again', APPEARANCE_TOP ) ),
                   'L with the check box focused did not show the Layers tab as it was' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'check_box_keys' ) )

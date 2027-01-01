#!/usr/bin/env python3
#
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
Undo on the 3D Models tab of Footprint Properties (#1207): one step takes back all of an alignment of a model by picking
points, and no step made on one model is applied to another.  Only the fields are compared with references: the drawn
model depends on the machine's Mesa.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The footprint on the zoomed board, in window coordinates
FOOTPRINT = ( 527, 505 )
# Places in the dialog, from its top left corner.  It is centered, so where it lies in the window follows from its size,
# which the fonts decide
TAB_3D_MODELS = ( 428, 29 )
FIRST_MODEL_ROW = ( 224, 92 )
SECOND_MODEL_ROW = ( 224, 123 )
OFFSET_X_PLUS = ( 196, 686 )
FIELDS = ( 10, 372, 210, 405 )
# The Align button, from the top right corner
ALIGN = ( -92, 392 )
# The preview lies between the fields and the view buttons; the model's face is in its middle, the first pad left of it
PREVIEW_LEFT = 232
PREVIEW_RIGHT_MARGIN = 45
PREVIEW_TOP = 414
PREVIEW_HEIGHT = 427
MODEL_FACE_FROM_TOP = 492
FIRST_PAD_FROM_MIDDLE = ( -86, 708 )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'model_align.kicad_pcb' )
    main_windows = { window[0] for window in session.mapped_windows() }
    session.double_click( *FOOTPRINT )

    def dialogs():
        return [ window for window in session.mapped_windows()
                 if window[0] not in main_windows and 'Footprint Properties' in window[1] ]

    dialog = harness.wait_for( dialogs, 30, 'Footprint Properties' )[0][0]

    # With no window manager the editor can stay over its dialog, which is then raised once it has settled. It may be
    # on top already, so the raise waits for the stacking order and not for the picture to change (#1341)
    session.wait_idle()
    session.raise_window( dialog )
    session.wait_idle()
    left, top, width = next( window[2:5] for window in dialogs() )

    def at( place ):
        return ( left + place[0] + ( width if place[0] < 0 else 0 ), top + place[1] )

    middle = left + ( PREVIEW_LEFT + width - PREVIEW_RIGHT_MARGIN ) // 2
    preview = ( left + PREVIEW_LEFT, top + PREVIEW_TOP, width - PREVIEW_LEFT - PREVIEW_RIGHT_MARGIN, PREVIEW_HEIGHT )
    fields = at( FIELDS[:2] ) + FIELDS[2:]

    def click_and_wait( position, region = fields ):
        session.click( *position )
        session.wait_idle( region )

    def undo():
        session.key( 'ctrl+z', window = dialog )
        session.wait_idle( fields )

    click_and_wait( at( TAB_3D_MODELS ), preview )
    session.check_picture( 'first_model', fields )

    # Align the first model by a face and a pad, which writes rotation and offset at once
    click_and_wait( at( ALIGN ), preview )
    click_and_wait( ( middle, top + MODEL_FACE_FROM_TOP ), preview )
    click_and_wait( ( middle + FIRST_PAD_FROM_MIDDLE[0], top + FIRST_PAD_FROM_MIDDLE[1] ), preview )
    session.check_picture( 'aligned', fields )
    undo()
    session.check_picture( 'alignment_undone', fields )

    # A change of the first model's offset, then the second model: undo must leave the second one alone
    click_and_wait( at( OFFSET_X_PLUS ) )
    click_and_wait( at( SECOND_MODEL_ROW ) )
    session.check_picture( 'second_model', fields )
    undo()
    session.check_picture( 'second_model_after_undo', fields )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'model_undo_3d', demo = 'model_align' ) )

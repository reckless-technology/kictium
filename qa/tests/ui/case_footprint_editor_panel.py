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
The footprint editor's PCB Library panel (#303, piece 1), on the demo's project library of four footprints. Captured:
the panel as the editor opens it (Mask with Apply, Clear and Magnify, the mode with Select, Zoom and Clear Existing, the
Footprints list with Place, Add, Delete and Edit, the Footprint Primitives and the preview); a footprint chosen in the
list, which lists its own primitives; the Mask, which keeps the footprints that match (TO*) and gives the rest back when
cleared; a primitive chosen, which opens its footprint on the canvas and selects it (the Properties panel says Pad); and
Delete on the list, which asks, and then removes the footprint's file from the library and its row from the list.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import footprint_editor_session as editor

# The preview is a canvas, drawn a moment after the rest of the panel and zoomed to fit a moment after that. A mask is in
# the picture's own coordinates, the 252 by 600 panel and not the screen: the preview is its bottom 110 rows
PREVIEW = ( 0, 490, 252, 110 )
PROPERTIES_TITLE = ( 1300, 66, 300, 44 )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    session.check_picture( 'opened', editor.PANEL, masks = [ PREVIEW ] )

    # RV2X4 is listed with its three pads and its primitives
    session.click( *editor.FOOTPRINT_ROWS['RV2X4'] )
    session.wait_idle()
    session.check_picture( 'rv2x4', editor.PANEL, masks = [ PREVIEW ] )

    # The Mask: TO* keeps TO-92 only, and Clear gives the others back
    session.click( *editor.PANEL_MASK_BOX )
    session.key( 'T', 'O', 'asterisk' )
    session.click( *editor.PANEL_APPLY )
    session.wait_idle()
    session.check_picture( 'masked', editor.PANEL, masks = [ PREVIEW ] )

    session.click( *editor.PANEL_CLEAR )
    session.wait_idle()
    session.check_picture( 'cleared', editor.PANEL, masks = [ PREVIEW ] )

    # A primitive chosen is selected on the canvas, in the footprint it belongs to
    session.click( *editor.FOOTPRINT_ROWS['40tex-Ell600'] )
    session.wait_idle()
    session.click( *editor.FIRST_PRIMITIVE_ROW )
    session.wait_idle()
    session.check_picture( 'primitive_selected', PROPERTIES_TITLE )

    # Delete asks, and then the footprint's file is gone and its row too
    library = os.path.join( session.project_directory, 'libs', 'pic_programmer_fp.pretty' )
    target = os.path.join( library, 'TO-92.kicad_mod' )

    session.check( os.path.exists( target ), 'the demo library has no TO-92 to delete' )
    session.click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_idle()

    before = { window[0] for window in session.mapped_windows() }
    session.click( *editor.PANEL_BUTTONS['delete'] )

    def question():
        return [ window for window in session.mapped_windows() if window[0] not in before and window[4] > 100 ]

    asked = harness.wait_for( question, 30, 'the question Delete asks' )
    session.check( os.path.exists( target ), 'Delete removed the footprint without asking' )
    session.wait_idle()
    session.key( 'Return', window = asked[0][0] )

    harness.wait_for( lambda: not os.path.exists( target ), 30, 'TO-92 to be deleted from the library' )
    session.wait_idle()
    session.check_picture( 'deleted', editor.PANEL, masks = [ PREVIEW ] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_editor_panel' ) )

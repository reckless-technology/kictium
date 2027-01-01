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
Footprint Properties is no wider for a long folder name (#1289).  The 3D Models page lists the model folders in a
choice, which GTK makes as wide as its longest name, so the whole dialog grew with the project's own path: in this
suite, with a folder named at random, to a different width in every run.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The footprint on the zoomed board, in window coordinates
FOOTPRINT = ( 527, 505 )
# A model folder far longer than the dialog is wide.  Nothing need be there
LONG_FOLDER = '/' + '/'.join( [ 'a_model_folder_with_a_long_name' ] * 8 )
# The General page's field grid asks for 800 pixels; with its borders the dialog is some 840
WIDEST = 900


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'model_align.kicad_pcb',
                          extra_common = { 'environment': { 'vars': { 'KICAD8_3DMODEL_DIR': LONG_FOLDER } } } )
    main_windows = { window[0] for window in session.mapped_windows() }
    session.double_click( *FOOTPRINT )

    def dialogs():
        return [ window for window in session.mapped_windows()
                 if window[0] not in main_windows and 'Footprint Properties' in window[1] ]

    harness.wait_for( dialogs, 30, 'Footprint Properties' )
    session.wait_idle()
    width = dialogs()[0][4]

    if width > WIDEST:
        raise harness.CaseFailure( 'Footprint Properties is %d pixels wide; expected at most %d' % ( width, WIDEST ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_dialog_width', demo = 'model_align' ) )

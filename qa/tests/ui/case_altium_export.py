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
Export to Altium Designer: in the PCB editor under the Altium-style profile a fast F, E, A (File > Export > Altium
Designer Project...) opens the export dialog, which is captured. Export writes the project, the schematic sheet, the
board and the two libraries into the project's "-altium" folder, and the summary dialog (the files written, the losses
and the log file) is captured and closed with Enter. Nothing here has been opened in Altium Designer itself.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

EXPORT_TITLE = r'^Export to Altium Designer$'


def new_dialog( session, before ):
    return [ entry for entry in session.mapped_windows()
             if entry[0] not in before and entry[4] > 200 and entry[5] > 100 ]


def case( session, arguments ):
    session.start_editor( 'pcb' )

    session.key( 'f', 'e', 'p' )
    dialog = harness.wait_for( lambda: session.search_windows( EXPORT_TITLE ), 15, 'the export dialog' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == dialog[0] ][0]
    # the folder's name carries the scratch directory's random name: the prompt and the buttons are captured, not it
    left, top, width, height = geometry[2:6]
    session.check_picture( 'dialog_prompt', ( left, top, 520, 50 ) )
    session.check_picture( 'dialog_buttons', ( left + 20, top + height - 55, 500, 55 ) )

    before = { entry[0] for entry in session.mapped_windows() }
    session.key( 'Return', window = dialog[0] )

    # the summary is a new window with the same title, once the export has run
    summary = harness.wait_for( lambda: [ entry for entry in new_dialog( session, before )
                                          if entry[1] == 'Export to Altium Designer' ], 60, 'the summary dialog' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == summary[0][0] ][0]
    # the summary names the folder, which carries the scratch directory's random name: the headline and the loss
    # list are captured, and the rows with the folder are not
    left, top, width, height = geometry[2:6]
    session.check_picture( 'summary_headline', ( left, top, 700, 30 ) )
    session.check_picture( 'summary_losses', ( left, top + 65, 700, height - 65 - 95 ) )

    folder = os.path.join( session.project_directory, 'pic_programmer-altium' )

    for name in ( 'pic_programmer.PrjPcb', 'pic_programmer.SchDoc', 'pic_programmer.PcbDoc',
                  'pic_programmer.SchLib', 'pic_programmer.PcbLib', 'pic_programmer-altium-export.txt' ):
        path = os.path.join( folder, name )
        session.check( os.path.isfile( path ) and os.path.getsize( path ) > 0, '%s was not written' % name )

    session.key( 'Return', window = summary[0][0] )
    harness.wait_for( lambda: not [ entry for entry in new_dialog( session, before )
                                    if entry[1] == 'Export to Altium Designer' ], 10, 'the summary to close' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'altium_export' ) )

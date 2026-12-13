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
Altium-style schematic annotation: in the schematic editor T A R (Tools > Annotation > Reset Schematic Designators) asks
and clears every designator, T A A opens the Annotate dialog with its four processing orders and the proposed change
list (captured), and Accept Changes opens the Engineering Change Order with the designator rows. Closing both leaves the
schematic modified, and T A U (Annotate Schematics Quietly) numbers everything again without a dialog.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Annotate$'
ORDER_TITLE = r'^Engineering Change Order'


def case( session, arguments ):
    session.start_editor( 'sch' )
    session.check( '*' not in session.window_title(), 'the schematic starts modified' )

    # Reset: a question first, answered yes
    before = { entry[0] for entry in session.mapped_windows() }
    session.key( 't', 'a', 'r' )
    question = harness.wait_for( lambda: [ entry for entry in session.mapped_windows()
                                           if entry[0] not in before and entry[4] > 100 ], 15, 'the reset question' )
    session.check_picture( 'question', question[0][2:6] )
    session.key( 'Return', window = question[0][0] )
    session.wait_title( r'\*' )

    # The Annotate dialog proposes numbers for the cleared designators
    session.key( 't', 'a', 'a' )
    dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Annotate dialog' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == dialog[0] ][0]

    # The pointer rests on blank ground above the dialog, so no tool tip or hover is in the picture: the dialog opens
    # with the Sheet start index field where the pointer was left (#679)
    session.move( geometry[2] + 300, geometry[3] - 20 )
    session.wait_idle( geometry[2:6] )
    session.check_picture( 'dialog', geometry[2:6] )

    # Accept Changes (the button's mnemonic is not defined: it is the default of the dialog's buttons by tab order)
    session.click( geometry[2] + geometry[4] - 220, geometry[3] + geometry[5] - 30 )
    order = harness.wait_for( lambda: session.search_windows( ORDER_TITLE ), 15, 'the change order' )
    session.wait_idle( None )
    order_geometry = [ entry for entry in session.mapped_windows() if entry[0] == order[0] ][0]
    session.check_picture( 'order', order_geometry[2:6] )

    session.key( 'Escape', window = order[0] )
    harness.wait_for( lambda: not session.search_windows( ORDER_TITLE ), 10, 'the change order to close' )
    session.key( 'Escape', window = dialog[0] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )

    # Annotate Quietly: no dialog, and the schematic stays modified
    session.key( 't', 'a', 'u' )
    session.wait_idle( None )
    session.check( not session.search_windows( DIALOG_TITLE ), 'Annotate Quietly opened the dialog' )
    session.check( re.search( r'\*', session.window_title() ), 'the schematic is not modified' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'annotate_schematic' ) )

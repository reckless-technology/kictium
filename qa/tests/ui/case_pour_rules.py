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
The Polygon Manager's rule buttons (#298): on a board with two pours, GND Top and GND Bottom, the list has a Class
column and, under it, a second row of buttons: New Clearance Rule..., New Connect Style... and Polygon Class....
New Clearance Rule... offers the selected pour; choosing it asks for the clearance. Cancelling that and then the
manager leaves the project's design rules file as it was. What the rules hold, and what they do to a fill, is the unit
test PourRules.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'Zone Manager|Polygon'
VALUE_DIALOG_TITLE = r'New Clearance Rule'
RULES_FILE = 'polygon_rules.kicad_dru'


def case( session, arguments ):
    session.start_editor( 'pcb', is_infobar_shown = False, project_file = 'polygon_rules.kicad_pcb' )

    rules_path = os.path.join( session.project_directory, RULES_FILE )

    with open( rules_path, 'rb' ) as handle:
        rules_before = handle.read()

    session.move( 500, 450 )
    session.key( 't', 'g', 'm' )
    dialog = harness.wait_for( lambda: session.find_window( DIALOG_TITLE ), 20, 'the Polygon Manager' )
    session.wait_idle( None )
    window = session.window_geometry( dialog )
    session.check_picture( 'manager', window )

    # New Clearance Rule... (Alt+L), For the Selected Polygon (S): the list opens with its first pour selected
    session.key( 'alt+l', window = dialog )
    session.wait_idle( None )
    session.key( 's', refocus = False )
    value_dialog = harness.wait_for( lambda: session.find_window( VALUE_DIALOG_TITLE ), 20,
                                     'the New Clearance Rule value dialog' )
    session.wait_idle( None )
    session.check_picture( 'clearance', session.window_geometry( value_dialog ) )

    # Cancel the value, then the manager: no rule is made and the rules file is as it was
    session.key( 'Escape', window = value_dialog )
    harness.wait_for( lambda: session.find_window( VALUE_DIALOG_TITLE ) is None, 20,
                      'the value dialog to close' )
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( DIALOG_TITLE ) is None, 20, 'the Polygon Manager to close' )

    with open( rules_path, 'rb' ) as handle:
        session.check( handle.read() == rules_before, 'cancelling changed ' + RULES_FILE )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_rules', demo = 'polygon_rules' ) )

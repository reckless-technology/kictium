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
A footprint which already has a name that a new one may not have keeps it: OK in its properties, with the name left as
it is, is accepted (#1142). The scratch copy of the demo library gets TO-92 under the name "TO-92?".
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor


def case( session, arguments ):
    copy_demo = session.copy_demo

    def copy_demo_with_old_name():
        directory = copy_demo()
        library = os.path.join( directory, 'libs', 'pic_programmer_fp.pretty' )

        with open( os.path.join( library, 'TO-92.kicad_mod' ), 'r' ) as handle:
            text = handle.read()

        with open( os.path.join( library, 'TO-92?.kicad_mod' ), 'w' ) as handle:
            handle.write( text.replace( '(footprint "TO-92"', '(footprint "TO-92?"', 1 ) )

        os.remove( os.path.join( library, 'TO-92.kicad_mod' ) )
        return directory

    session.copy_demo = copy_demo_with_old_name
    editor.open_footprint_editor( session )

    # It sorts where TO-92 did
    session.double_click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_idle()

    # T R opens the footprint's properties
    session.key( 't', 'r' )
    dialog = session.wait_for_window( r'Footprint Properties' )
    session.wait_idle()

    # Its OK button: Return would go to the fields' grid, which has the focus
    geometry = [ window for window in session.mapped_windows() if window[0] == dialog ][0]
    session.click( geometry[2] + geometry[4] - 60, geometry[3] + geometry[5] - 22 )
    harness.wait_for( lambda: session.find_window( r'Footprint Properties' ) is None, 20,
                      'the properties to accept the name unchanged' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_old_name' ) )

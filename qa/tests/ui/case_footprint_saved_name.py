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
The footprint editor says under which name it saved a footprint whose name no library file can have everywhere
(#1362). The scratch copy of the demo library gets TO-92 under the name "TO-92?"; Duplicate Footprint asks for
"TO-92?_1", which is saved as "TO-92__1", and the message says so.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import footprint_editor as editor

# The footprint's row in the library tree, where TO-92 sorts, and Duplicate Footprint in the menu a right click there
# opens
TREE_ROW = ( 82, 265 )
DUPLICATE_ENTRY = ( 175, 501 )


def case( session, arguments ):
    copy_demo = session.copy_demo
    libraries = []

    def copy_demo_with_old_name():
        directory = copy_demo()
        library = os.path.join( directory, 'libs', 'pic_programmer_fp.pretty' )
        libraries.append( library )

        with open( os.path.join( library, 'TO-92.kicad_mod' ), 'r' ) as handle:
            text = handle.read()

        with open( os.path.join( library, 'TO-92?.kicad_mod' ), 'w' ) as handle:
            handle.write( text.replace( '(footprint "TO-92"', '(footprint "TO-92?"', 1 ) )

        os.remove( os.path.join( library, 'TO-92.kicad_mod' ) )
        return directory

    session.copy_demo = copy_demo_with_old_name
    editor.open_footprint_editor( session )

    session.open_menu( *TREE_ROW, button = 3 )
    session.wait_idle()
    session.click( *DUPLICATE_ENTRY )

    message = session.wait_for_window( r'^Information$' )
    session.wait_idle()
    session.key( 'Return', window = message )
    harness.wait_for( lambda: session.find_window( r'^Information$' ) is None, 20, 'the message to close' )

    names = sorted( name for name in os.listdir( libraries[0] ) if name.startswith( 'TO-92' ) )
    session.check( names == [ 'TO-92?.kicad_mod', 'TO-92__1.kicad_mod' ], 'the library holds %s' % names )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'footprint_saved_name' ) )

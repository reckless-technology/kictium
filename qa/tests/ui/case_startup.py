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
Startup and toolbars: the PCB editor and the schematic editor each start on the demo project, and the menu bar, toolbars
and panels match their reference pictures.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


# the menu bar with the toolbars along the top, then the toolbar columns down each side, per editor, and the panels
# (Properties, Appearance, the selection filter, the schematic hierarchy)
REGIONS = {
    'pcb': { 'top': ( 0, 0, 1600, 104 ), 'left': ( 0, 104, 36, 640 ), 'right': ( 1020, 104, 38, 830 ),
                'panels': ( 1058, 66, 542, 872 ) },
    'sch': { 'top': ( 0, 0, 1600, 66 ), 'left': ( 206, 66, 38, 330 ), 'right': ( 1260, 66, 36, 640 ),
                  'hierarchy': ( 0, 66, 204, 872 ), 'panels': ( 1296, 66, 304, 872 ) },
}


def case( session, arguments ):
    session.start_editor( arguments.editor )

    # state first: the window is the editor on the demo project
    title = session.window_title()
    session.check( 'pic_programmer' in title, 'the title does not name the project: %r' % title )

    for name, region in REGIONS[arguments.editor].items():
        session.check_picture( name, region )


def add_arguments( parser ):
    parser.add_argument( '--editor', required = True, choices = ( 'pcb', 'sch' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'startup', add_arguments ) )

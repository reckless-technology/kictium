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
The separate 3D viewer: in pcbnew View > 3D Viewer (V W) opens it, an orbit drag (Shift and the right button) changes
the 3D picture, 2 returns to the editor and hides the viewer, and V W shows it again with the camera as it was left. 3 in
the editor shows the board in 3D in its own tab instead (case_docked_3d.py).

The viewer is software-rendered here, and a picture of it is only compared with another taken in the same run, never
with a stored one, so a different Mesa cannot fail the case.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the viewer's canvas, with its window at the origin at its default size
CANVAS_REGION = ( 0, 62, 1085, 633 )


def show_viewer( session ):
    session.key( 'v', 'w' )
    harness.wait_for( lambda: session.search_windows( '3D Viewer' ), 30, 'the 3D Viewer window' )
    viewer = session.search_windows( '3D Viewer' )[0]
    session.wait_idle( CANVAS_REGION )
    return viewer


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.check( not session.search_windows( '3D Viewer' ), 'the 3D Viewer is open before View > 3D Viewer' )

    viewer = show_viewer( session )
    before = session.capture( 'before_orbit', CANVAS_REGION )

    session.drag( 500, 300, 640, 360, button = 3, modifier = 'shift' )
    orbited = session.capture( 'orbited', CANVAS_REGION )
    session.check( session.pictures_differ( before, orbited ), 'the orbit drag did not change the 3D picture' )

    session.key( '2', window = viewer )
    harness.wait_for( lambda: not session.search_windows( '3D Viewer' ), 15, 'the 3D Viewer to be hidden' )
    session.check( 'PCB Editor' in session.window_title(), 'the PCB editor is not showing after 2' )

    show_viewer( session )
    again = session.capture( 'shown_again', CANVAS_REGION )
    session.check( not session.pictures_differ( orbited, again ), 'the camera was not kept: the picture changed' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, '3d_viewer' ) )

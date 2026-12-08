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
Starting without the image archive: the schematic editor and the PCB editor start from a build root that has no
resources/images.tar.gz (issue 176), report it, and come up with placeholder icons.  Closing the window must then quit
the program cleanly: it once crashed in the frame's destructor, which deregistered an API handler from a server the
program had already torn down.
"""

import os
import signal
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    editor = arguments.editor
    session.launch( editor, executable = session.stage_build_without_images( editor ) )

    # the start is degraded, not refused: the window is up, and the missing archive was reported
    session.check( session.editor.poll() is None, editor + ' exited during a start without its images' )
    reported = any( entry[1].endswith( 'Error' ) for entry in session.mapped_windows() )
    session.check( reported, 'the missing image archive was not reported' )
    session.dismiss_error_dialogs()

    session.close_window( session.window_id )
    harness.wait_for( lambda: session.editor.poll() is not None, 90, editor + ' to quit' )
    code = session.editor.returncode

    if code < 0:
        signal_name = signal.Signals( -code ).name
        raise harness.CaseFailure( '%s was killed by %s on quitting' % ( editor, signal_name ) )

    session.check( code == 0, '%s quit with exit code %d' % ( editor, code ) )


def add_arguments( parser ):
    parser.add_argument( '--editor', required = True, choices = ( 'pcb', 'sch' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'no-images', add_arguments ) )

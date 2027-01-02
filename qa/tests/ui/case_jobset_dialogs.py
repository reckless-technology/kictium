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
A job's settings window shows the job's own values (#1361).  In the project manager's job set editor the first netlist
job is opened and accepted unchanged, then the second, and the job set is saved: the second job must still hold its own
format, file name and options.  Both windows have one title, so what a dialog remembers of the first would be put over
the second's values unless the job set editor says that it is editing a job.

A PostScript job which uses the board's plot settings is opened and accepted in the same run: its window must start
with the board's scale in its fields, which OK reads back.

The windows are closed by their OK buttons and nothing is compared as a picture: the saved file is the result.
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'jobset_dialogs.kicad_pro' )

# Inside the manager's window (1600 x 1000): the job set's file in the project tree, the rows of the job list, and the
# Save Jobset button
JOBSET_FILE = ( 161, 134 )
JOB_ROWS = { 'first netlist': ( 700, 102 ), 'second netlist': ( 700, 133 ), 'postscript': ( 700, 164 ) }
SAVE_BUTTON = ( 1323, 948 )

# The OK button, from a dialog's bottom right corner
OK_BUTTON = ( -55, -22 )


def accept_job( session, manager_origin, job, title ):
    """Open a job's settings with a double click on its row, and accept them unchanged with OK."""
    before = { window[0] for window in session.mapped_windows() }
    x, y = JOB_ROWS[job]
    session.double_click( manager_origin[0] + x, manager_origin[1] + y )

    def dialog():
        return [ window for window in session.mapped_windows() if window[0] not in before and window[1] == title ]

    # the first job of each kind loads its editor
    window = harness.wait_for( dialog, 90, 'the window "%s"' % title )[0]
    session.wait_idle()
    dialog_id, _, left, top, width, height = window
    session.click( left + width + OK_BUTTON[0], top + height + OK_BUTTON[1] )
    harness.wait_for( lambda: dialog_id not in { found[0] for found in session.mapped_windows() }, 30,
                      'the window "%s" to close' % title )
    session.wait_idle()


def case( session, arguments ):
    manager = session.launch( 'kicad' )
    session.wait_idle()

    x, y, _, _ = session.window_geometry( manager )
    session.double_click( x + JOBSET_FILE[0], y + JOBSET_FILE[1] )
    session.wait_idle()

    path = os.path.join( session.project_directory, 'jobs.kicad_jobset' )

    with open( path, 'rb' ) as handle:
        unsaved = handle.read()

    accept_job( session, ( x, y ), 'first netlist', 'Export Netlist Job Settings' )
    accept_job( session, ( x, y ), 'second netlist', 'Export Netlist Job Settings' )
    accept_job( session, ( x, y ), 'postscript', 'Export Postscript Job Settings' )
    session.click( x + SAVE_BUTTON[0], y + SAVE_BUTTON[1] )

    def saved():
        with open( path, 'rb' ) as handle:
            contents = handle.read()

        # a file which is still being written does not parse
        try:
            return contents != unsaved and json.loads( contents )
        except ValueError:
            return None

    jobs = harness.wait_for( saved, 30, 'the job set to be saved' )['jobs']
    first, second, postscript = ( job['settings'] for job in jobs )

    def check( settings, name, expected ):
        for key, value in expected.items():
            session.check( settings.get( key ) == value,
                           '%s job: %s is %r, not %r' % ( name, key, settings.get( key ), value ) )

    check( first, 'first netlist', { 'format': 'orcadpcb2', 'output_filename': 'first.net' } )
    check( second, 'second netlist',
           { 'format': 'spice', 'output_filename': 'second.cir', 'spice.save_all_voltages': True,
             'spice.save_all_currents': False } )
    # OK takes the job off the board's settings, with what the fields showed: a board as loaded has no fine scale
    check( postscript, 'PostScript',
           { 'use_global_settings': False, 'x_scale_factor': 1.0, 'y_scale_factor': 1.0,
             'track_width_correction': 0.0 } )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'jobset_dialogs', demo = 'jobset_dialogs' ) )

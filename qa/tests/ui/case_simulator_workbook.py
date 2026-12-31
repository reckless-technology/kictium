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
The simulator writes the workbook it was given (#1179).  The rectifier demo has the workbook rectifier.wbk.

--scenario folder: the project names books/rectifier.wbk, and another rectifier.wbk lies beside the project.  The grid is
turned off, the simulator closed and the question to save answered with Save.  The workbook in books/ is written and the
one beside the project is left alone.
--scenario variable: the workbook is named $WBKCASE.wbk, with WBKCASE set to "other" and an other.wbk beside it.  Ctrl+S
writes $WBKCASE.wbk, not other.wbk.
"""

import json
import os
import shutil
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SIMULATOR_TITLE = r'Simulator'
QUESTION_TITLE = r'^Save Changes[?]$'


def read_bytes( path ):
    with open( path, 'rb' ) as handle:
        return handle.read()


def case( session, arguments ):
    scenario = arguments.scenario
    name = os.path.join( 'books', 'rectifier.wbk' ) if scenario == 'folder' else '$WBKCASE.wbk'
    session.env[ 'WBKCASE' ] = 'other'
    copy_demo = session.copy_demo

    def copy_with_workbook():
        project = copy_demo()
        original = os.path.join( project, 'rectifier.wbk' )
        named = os.path.join( project, name )
        os.makedirs( os.path.dirname( named ), exist_ok = True )
        shutil.copyfile( original, named )

        if scenario == 'variable':
            shutil.copyfile( original, os.path.join( project, 'other.wbk' ) )
            os.remove( original )

        settings_path = os.path.join( project, 'rectifier.kicad_pro' )

        with open( settings_path, 'r' ) as handle:
            settings = json.load( handle )

        settings[ 'schematic' ][ 'ngspice' ][ 'workbook_filename' ] = name

        with open( settings_path, 'w' ) as handle:
            json.dump( settings, handle, indent = 2 )

        return project

    session.copy_demo = copy_with_workbook
    session.launch( 'sch', project_file = 'rectifier.kicad_sch' )
    session.wait_idle()

    project = session.project_directory
    named = os.path.join( project, name )
    other = os.path.join( project, 'rectifier.wbk' if scenario == 'folder' else 'other.wbk' )
    named_before = read_bytes( named )
    other_before = read_bytes( other )

    session.key( 't', 's' )
    simulator = session.wait_for_window( SIMULATOR_TITLE )
    session.wait_idle()
    # The grid turned off is a change of the workbook
    session.key( 'v', 'g', window = simulator )
    session.wait_idle()

    if scenario == 'folder':
        session.close_window( simulator )
        question = session.wait_for_window( QUESTION_TITLE )
        session.wait_idle()
        session.key( 'alt+s', window = question )
    else:
        session.key( 'ctrl+s', window = simulator )

    harness.wait_for( lambda: read_bytes( named ) != named_before or read_bytes( other ) != other_before, 30,
                      'a workbook to be written' )
    session.wait_idle()
    session.check( read_bytes( other ) == other_before,
                   'the simulator wrote %s, not %s' % ( os.path.basename( other ), name ) )
    session.check( read_bytes( named ) != named_before, 'the simulator did not write %s' % name )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = ( 'folder', 'variable' ), default = 'folder' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'simulator_workbook', add_arguments,
                                demo = os.path.join( 'simulation', 'rectifier' ) ) )

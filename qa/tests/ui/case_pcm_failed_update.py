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
A package update which fails leaves the installed version in place (#1179).  A library package is installed from a
file, and then updated from a file which holds an entry outside the package's folder: the update is refused part way.
"""

import glob
import json
import os
import sys
import zipfile

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'pic_programmer.kicad_pro' )

# A repository which cannot be reached, so that the case asks nothing of the network
SETTINGS = { 'pcm': { 'repositories': [ { 'name': 'none', 'url': 'http://127.0.0.1:9/repository.json' } ],
                      'check_for_updates': False } }

MANAGER_TITLE = r'^Plugin And Content Manager$'
ERROR_TITLE = r'Error$'
CHOOSER_TITLE = r'^Install Package$'
UPDATE_TITLE = r'^Update package$'
PROGRESS_TITLE = r'^Applying Package Changes$'

# "Plugin and Content Manager" in the project manager's window; in its own, the server error's OK and
# "Install from File...", from its top left corner
LAUNCHER = ( 550, 467 )
ERROR_OK = ( 479, 309 )
INSTALL_FROM_FILE = ( 176, 518 )
CLOSE = ( 900, 518 )

IDENTIFIER = 'com.example.qa'
FOOTPRINT = os.path.join( 'footprints', 'com_example_qa', 'qa.pretty', 'a.kicad_mod' )


def write_package( path, version, entries ):
    metadata = { 'name': 'QA package', 'description': 'A package', 'description_full': 'A package of one footprint',
                 'identifier': IDENTIFIER, 'type': 'library', 'license': 'GPL-3.0-only', 'resources': {},
                 'author': { 'name': 'QA', 'contact': {} },
                 'versions': [ { 'version': version, 'status': 'stable', 'kicad_version': '9.0' } ] }

    with zipfile.ZipFile( path, 'w' ) as archive:
        archive.writestr( 'metadata.json', json.dumps( metadata ) )

        for name, content in entries:
            archive.writestr( name, content )


def case( session, arguments ):
    session.launch( 'kicad', extra_editor = SETTINGS )
    session.wait_idle()

    # in the project's folder, where the file chooser opens: a name alone is then all there is to type, which the
    # chooser's completion cannot spoil
    entry = 'footprints/qa.pretty/a.kicad_mod'
    write_package( os.path.join( session.project_directory, 'first.zip' ), '1.0', [ ( entry, 'version one' ) ] )
    write_package( os.path.join( session.project_directory, 'second.zip' ), '2.0',
                   [ ( entry, 'version two' ), ( 'footprints/../../escape', 'outside' ) ] )

    def installed():
        found = glob.glob( os.path.join( session.documents_home, '**', '3rdparty', FOOTPRINT ), recursive = True )

        if not found:
            return None

        with open( found[ 0 ] ) as handle:
            return handle.read()

    def open_manager():
        session.click( *LAUNCHER )
        window = session.wait_for_window( MANAGER_TITLE )
        session.wait_idle()

        # The unreachable repository may or may not be reported
        if session.find_window( ERROR_TITLE ):
            left, top = session.window_geometry( window )[ :2 ]
            session.click( left + ERROR_OK[ 0 ], top + ERROR_OK[ 1 ] )
            harness.wait_for( lambda: session.find_window( ERROR_TITLE ) is None, 15, 'the server error to close' )
            session.wait_idle()

        return window

    def install( name ):
        window = open_manager()
        left, top = session.window_geometry( window )[ :2 ]
        session.click( left + INSTALL_FROM_FILE[ 0 ], top + INSTALL_FROM_FILE[ 1 ] )
        session.wait_for_window( CHOOSER_TITLE, 30 )
        session.wait_idle()
        session.key( 'ctrl+l', refocus = False )
        session.wait_idle()
        session._run( [ 'xdotool', 'type', '--delay', '20', name ] )
        session.wait_idle()
        session.key( 'Return', refocus = False )
        harness.wait_for( lambda: session.find_window( CHOOSER_TITLE ) is None, 30, 'the file chooser to close' )

    def close_manager():
        window = session.wait_for_window( MANAGER_TITLE )
        left, top = session.window_geometry( window )[ :2 ]
        session.click( left + CLOSE[ 0 ], top + CLOSE[ 1 ] )
        harness.wait_for( lambda: session.find_window( MANAGER_TITLE ) is None, 30, 'the manager to close' )
        session.wait_idle()

    install( 'first.zip' )
    harness.wait_for( lambda: installed() == 'version one', 60, 'the first version to be installed' )
    session.wait_idle()
    close_manager()

    install( 'second.zip' )
    question = session.wait_for_window( UPDATE_TITLE, 30 )
    session.wait_idle()
    session.key( 'alt+y', window = question )
    harness.wait_for( lambda: session.find_window( UPDATE_TITLE ) is None, 15, 'the question to close' )
    # the progress window stays open on a failure, to show what went wrong
    session.wait_for_window( PROGRESS_TITLE, 30 )
    session.wait_idle()

    session.check( installed() == 'version one',
                   'after the failed update the installed footprint is %r' % installed() )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pcm_failed_update' ) )

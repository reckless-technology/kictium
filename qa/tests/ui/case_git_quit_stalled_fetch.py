#!/usr/bin/env python3
#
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
Quitting the project manager does not wait for a git fetch which has stalled (#1233).

The demo project's copy is made a repository whose remote is a server on this machine which takes the connection and
never answers. The project manager fetches in the background once the project is open; with that fetch waiting, the
window is closed, and the program has to end within a few seconds. The repository is then checked with git.
"""

import os
import shutil
import socket
import subprocess
import sys
import threading
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'pic_programmer.kicad_pro' )

# The program's own end takes a few seconds, and the libgit2 limit on a silent server, which a quit that waited for the
# fetch would reach, is two minutes.  The end saves the settings files and syncs each to disk, which takes long on a busy
# machine: ten copies of this case side by side beside writes to disk ended in up to 20.4 s on the development laptop
# (2027-01-01, #1377), past the limit of 10 s there was here.  The run of CI which failed kept no stacks, so that it was
# the same cause there is inferred.
QUIT_SECONDS = 60


class SilentServer:
    """Accepts connections and never answers them."""

    def __init__( self ):
        self.listener = socket.socket()
        self.listener.bind( ( '127.0.0.1', 0 ) )
        self.listener.listen()
        self.port = self.listener.getsockname()[1]
        self.connections = []
        threading.Thread( target = self._accept, daemon = True ).start()

    def _accept( self ):
        while True:
            try:
                self.connections.append( self.listener.accept()[0] )
            except OSError:
                return


def git( directory, *arguments ):
    environment = dict( os.environ, GIT_CONFIG_GLOBAL = os.devnull, GIT_CONFIG_NOSYSTEM = '1' )
    return subprocess.run( [ 'git', '-c', 'user.name=Test', '-c', 'user.email=test@example.com', *arguments ],
                           cwd = directory, env = environment, check = True, capture_output = True, text = True )


def case( session, arguments ):
    if not shutil.which( 'git' ):
        raise harness.Skip( 'git is missing, so there is no repository to fetch into' )

    server = SilentServer()
    copy_demo = session.copy_demo

    def copy_into_repository():
        directory = copy_demo()
        git( directory, 'init', '--quiet', '--initial-branch=main' )
        git( directory, 'add', '--all' )
        git( directory, 'commit', '--quiet', '--message=demo' )
        git( directory, 'remote', 'add', 'origin', 'http://127.0.0.1:%d/demo.git' % server.port )
        return directory

    session.copy_demo = copy_into_repository
    manager = session.launch( 'kicad' )
    harness.wait_for( lambda: server.connections or None, 60, 'the background fetch to reach the server' )
    session.wait_idle()

    started = time.monotonic()
    session.close_window( manager )

    while session.editor.poll() is None and time.monotonic() - started < QUIT_SECONDS:
        time.sleep( 0.1 )

    seconds = time.monotonic() - started

    if session.editor.poll() is None:
        # the window is gone and the editor log says nothing, so where its threads stand is all there is to read
        stacks = session._record_timeout_stacks( 'quit' )
        session.check( False, 'the program was still running %.0f s after its window was closed; its threads: %s'
                       % ( seconds, stacks ) )

    print( 'the project manager ended %.1f s after its window was closed, with code %s'
           % ( seconds, session.editor.returncode ) )
    session.check( session.editor.returncode == 0, 'it ended with code %s' % session.editor.returncode )

    git( session.project_directory, 'fsck', '--full' )
    git( session.project_directory, 'status', '--porcelain' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'git_quit_stalled_fetch' ) )

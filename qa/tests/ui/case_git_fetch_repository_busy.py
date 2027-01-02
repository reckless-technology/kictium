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
A background fetch which finds the repository busy is tried again (#1377).

The demo project's copy is made a repository whose lock for git actions the case holds, as another process would. The
project manager's first fetch cannot take it; once the program has tried the lock the case lets go, and the fetch has to
reach the server soon, not a whole update interval later.
"""

import ctypes
import fcntl
import os
import select
import shutil
import sys
import threading
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_git_quit_stalled_fetch import SilentServer, git

harness.UiSession.EDITORS[ 'kicad' ] = ( 'kicad', r'Kictium [0-9]+\.[0-9]+$', 'pic_programmer.kicad_pro' )

IN_OPEN = 0x20


class HeldRepository:
    """Holds the repository's lock for git actions until another opens the lock file, which it does to try it."""

    def __init__( self, directory ):
        path = os.path.join( directory, '.git', 'kicad-action' )
        self.file = os.open( path, os.O_CREAT | os.O_RDWR, 0o666 )
        fcntl.flock( self.file, fcntl.LOCK_EX )

        libc = ctypes.CDLL( None, use_errno = True )
        self.watch = libc.inotify_init1( os.O_NONBLOCK )

        if self.watch < 0 or libc.inotify_add_watch( self.watch, os.fsencode( path ), IN_OPEN ) < 0:
            raise OSError( ctypes.get_errno(), 'the lock file cannot be watched' )

        self.was_tried = False
        threading.Thread( target = self._release, daemon = True ).start()

    def _release( self ):
        select.select( [ self.watch ], [], [] )
        self.was_tried = True
        # long enough for that try to have failed, well short of the second before the next
        time.sleep( 0.3 )
        fcntl.flock( self.file, fcntl.LOCK_UN )


def case( session, arguments ):
    if not shutil.which( 'git' ):
        raise harness.Skip( 'git is missing, so there is no repository to fetch into' )

    server = SilentServer()
    copy_demo = session.copy_demo
    held = []

    def copy_into_repository():
        directory = copy_demo()
        git( directory, 'init', '--quiet', '--initial-branch=main' )
        git( directory, 'add', '--all' )
        git( directory, 'commit', '--quiet', '--message=demo' )
        git( directory, 'remote', 'add', 'origin', 'http://127.0.0.1:%d/demo.git' % server.port )
        held.append( HeldRepository( directory ) )
        return directory

    session.copy_demo = copy_into_repository
    session.launch( 'kicad' )
    # the update interval is minutes, so only a retry reaches the server in this time
    harness.wait_for( lambda: server.connections or None, 60, 'the background fetch to reach the server' )
    session.check( held[0].was_tried, 'the repository was never found busy, so nothing was tested' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'git_fetch_repository_busy' ) )

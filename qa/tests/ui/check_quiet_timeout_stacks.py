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
When a wait on the editor or on the screen expires, the harness records what the editor's threads were doing (#739).
This checks that with a process of its own in the editor's place, one with two threads: the failure names a file that
lists both threads and, where gdb is installed and may attach, their call stacks. Each expired wait of a case has its
own file, up to three. And where nothing can be recorded the failure is still the wait's own, with nothing else raised
in its place.
"""

import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

STAND_IN = 'import threading, time\nthreading.Thread( target = time.sleep, args = ( 600, ) ).start()\n' \
           'print( "ready", flush = True )\ntime.sleep( 600 )\n'


def may_trace():
    """Whether the system lets one process trace another of its user that has permitted it."""
    try:
        with open( '/proc/sys/kernel/yama/ptrace_scope' ) as handle:
            return int( handle.read() ) <= 1
    except OSError:
        return True


def stand_in_session( editor, directory ):
    """A session that has only what the waits read, with a screen that never settles."""
    session = object.__new__( harness.UiSession )
    session.editor = editor
    session.output_dir = directory
    session.case_name = 'stand_in'
    session.captures = []
    session.stack_records = 0
    session.grab = lambda region: os.urandom( 8 )
    return session


def expired_wait( session, kind ):
    """The message of a wait that expires: 'editor' for the waits on the editor, 'screen' for wait_idle()."""
    try:
        if kind == 'editor':
            session._wait_for_editor( lambda: False, 0, 'the stand-in to go quiet', 0.01, {} )
        else:
            session.wait_idle( timeout = 0, interval = 0.01 )
    except harness.CaseFailure as failure:
        return str( failure )

    raise AssertionError( 'the wait did not expire' )


def check_record( message, path ):
    """The failure names the file, and the file holds both of the stand-in's threads."""
    assert 'timed out' in message and path in message, message

    with open( path ) as handle:
        stacks = handle.read()

    assert stacks.count( ', ticks ' ) == 2, stacks

    if shutil.which( 'gdb' ) and may_trace():
        assert stacks.count( '\n#0 ' ) == 2, stacks
    else:
        print( 'no call stacks checked: gdb is missing or tracing is not allowed here' )


def main():
    harness.MINIMUM_WAIT = 0

    with tempfile.TemporaryDirectory() as directory:
        editor = subprocess.Popen( [ sys.executable, '-c', STAND_IN ], stdout = subprocess.PIPE, text = True,
                                   preexec_fn = harness.die_with_harness() )

        def path( name ):
            return os.path.join( directory, 'stand_in.%s.txt' % name )

        try:
            assert editor.stdout.readline().strip() == 'ready'

            # every expired wait of a case keeps its own file, and the fourth records none
            session = stand_in_session( editor, directory )
            check_record( expired_wait( session, 'editor' ), path( 'quiet_timeout.stacks-1' ) )
            check_record( expired_wait( session, 'screen' ), path( 'idle_timeout.stacks-2' ) )
            check_record( expired_wait( session, 'editor' ), path( 'quiet_timeout.stacks-3' ) )
            recorded = sorted( os.listdir( directory ) )

            for kind in ( 'editor', 'screen' ):
                message = expired_wait( session, kind )
                assert 'timed out' in message and 'threads: not recorded' in message, message

            assert sorted( os.listdir( directory ) ) == recorded

            # the file cannot be written: something else already has its name
            os.mkdir( path( 'idle_timeout.stacks-1' ) )
            message = expired_wait( stand_in_session( editor, directory ), 'screen' )
            assert 'timed out' in message and 'threads: not recorded' in message, message
        finally:
            editor.kill()
            editor.wait()

        # the editor has already gone: there are no threads to read
        for kind in ( 'editor', 'screen' ):
            message = expired_wait( stand_in_session( editor, directory ), kind )
            assert 'timed out' in message and 'threads: not recorded' in message, message

    print( 'PASS' )


if __name__ == '__main__':
    main()

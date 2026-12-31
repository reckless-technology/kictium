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
When a wait on the editor expires, the harness records what the editor's threads were doing (#739). This checks that
with a process of its own in the editor's place, one with two threads that never goes quiet: the failure names a file
that lists both threads and, where gdb is installed and may attach, their call stacks. And where nothing can be
recorded the failure is still the wait's own, with nothing else raised in its place.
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


def expired_wait( editor, directory ):
    """The message of a wait that expires, on a session that has only what _wait_for_editor() reads."""
    session = object.__new__( harness.UiSession )
    session.editor = editor
    session.output_dir = directory
    session.case_name = 'stand_in'
    session.captures = []
    session.grab = lambda region: b''

    try:
        session._wait_for_editor( lambda: False, 0, 'the stand-in to go quiet', 0.01, {} )
    except harness.CaseFailure as failure:
        return str( failure )

    raise AssertionError( 'the wait did not expire' )


def main():
    harness.MINIMUM_WAIT = 0

    with tempfile.TemporaryDirectory() as directory:
        editor = subprocess.Popen( [ sys.executable, '-c', STAND_IN ], stdout = subprocess.PIPE, text = True,
                                   preexec_fn = harness.die_with_harness() )

        try:
            assert editor.stdout.readline().strip() == 'ready'
            message = expired_wait( editor, directory )
            path = os.path.join( directory, 'stand_in.quiet_timeout.stacks.txt' )
            assert 'timed out' in message and path in message, message

            with open( path ) as handle:
                stacks = handle.read()

            assert stacks.count( ', ticks ' ) == 2, stacks

            if shutil.which( 'gdb' ) and may_trace():
                assert stacks.count( '\n#0 ' ) == 2, stacks
            else:
                print( 'no call stacks checked: gdb is missing or tracing is not allowed here' )

            # the file cannot be written: something else already has its name
            os.remove( path )
            os.mkdir( path )
            message = expired_wait( editor, directory )
            assert 'timed out' in message and 'threads: not recorded' in message, message
        finally:
            editor.kill()
            editor.wait()

        # the editor has already gone: there are no threads to read
        os.rmdir( path )
        message = expired_wait( editor, directory )
        assert 'timed out' in message and 'threads: not recorded' in message, message

    print( 'PASS' )


if __name__ == '__main__':
    main()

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
The sampler behind kicad_ui_harness.ThreadStates (#998), run as a process of its own so that its reads never hold the
interpreter lock of the harness, which sends the pointer moves whose waits it measures.

    thread_states.py <pid> <output>

Every INTERVAL it reads each thread of <pid>: its state, faults and running time (stat, schedstat), and, for the
process's main thread and any thread asleep uninterruptibly, the kernel function and system call it waits in (wchan,
syscall); and the pressure totals and memory events of the process's control group. It reads nothing that takes the
process's address-space lock (never maps or smaps). On SIGTERM, or when <pid> is gone, it writes its samples to <output>
as JSON, a list of [ monotonic nanoseconds, { thread id: [ name, state, minor, major, run ns, wchan, syscall ] },
{ group value: total } ], and ends. CLOCK_MONOTONIC is the system's, so its times are the harness's.
"""

import json
import os
import re
import signal
import sys
import time

INTERVAL = 0.010


def read( path ):
    try:
        with open( path, 'r' ) as handle:
            return handle.read().strip()
    except OSError:
        return None


def cgroup_directory( pid ):
    for line in ( read( '/proc/%d/cgroup' % pid ) or '' ).splitlines():
        if line.startswith( '0::' ):
            directory = '/sys/fs/cgroup' + line[3:]
            return directory if os.path.isdir( directory ) else None

    return None


def thread( pid, tid ):
    base = '/proc/%d/task/%s/' % ( pid, tid )
    stat = read( base + 'stat' )

    if not stat or ')' not in stat:
        return None

    name = stat[stat.find( '(' ) + 1:stat.rfind( ')' )]
    rest = stat[stat.rfind( ')' ) + 2:].split()
    schedstat = ( read( base + 'schedstat' ) or '0' ).split()

    try:
        state, minor, major, run = rest[0], int( rest[7] ), int( rest[9] ), int( schedstat[0] )
    except ( IndexError, ValueError ):
        return None

    wchan = syscall = None

    if tid == str( pid ) or state == 'D':
        wchan = read( base + 'wchan' )
        syscall = ( read( base + 'syscall' ) or '' ).split( ' ' )[0] or None

    return [ name, state, minor, major, run, wchan, syscall ]


def group( directory ):
    values = {}

    if not directory:
        return values

    for resource in ( 'memory', 'io', 'cpu' ):
        for line in ( read( '%s/%s.pressure' % ( directory, resource ) ) or '' ).splitlines():
            found = re.search( r'total=(\d+)', line )

            if found:
                values['%s %s' % ( resource, line.split( ' ', 1 )[0] )] = int( found.group( 1 ) )

    for line in ( read( '%s/memory.events' % directory ) or '' ).splitlines():
        name, _, count = line.partition( ' ' )

        if name in ( 'high', 'max' ) and count.isdigit():
            values['memory.events ' + name] = int( count )

    return values


def main():
    pid, output = int( sys.argv[1] ), sys.argv[2]
    directory = cgroup_directory( pid )
    samples = []
    is_running = [ True ]

    def stop( signum, frame ):
        is_running[0] = False

    signal.signal( signal.SIGTERM, stop )

    while is_running[0]:
        try:
            tasks = os.listdir( '/proc/%d/task' % pid )
        except OSError:
            break

        threads = {}

        for tid in tasks:
            values = thread( pid, tid )

            if values:
                threads[tid] = values

        samples.append( [ time.monotonic_ns(), threads, group( directory ) ] )
        time.sleep( INTERVAL )

    with open( output, 'w' ) as handle:
        json.dump( samples, handle )


if __name__ == '__main__':
    main()

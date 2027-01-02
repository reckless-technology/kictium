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
A small harness that drives the real KiCad editors under a private Xvfb display, for the UI smoke suite.

A case is a Python script that builds a UiSession, drives the editor with keys and clicks, and checks what it sees,
either as state (the window title, a saved file, a settings file) or as pixels (a screenshot compared against a stored
reference). See README.md in this directory.

Exit codes follow ctest: 0 passed, 1 failed, 77 skipped (the SKIP_RETURN_CODE the CMake file sets). With
KICAD_UI_NO_SKIP=1, as CI sets it, a skip is a failure: the gate must run every case, not pass one it could not run.
"""

import argparse
import bisect
import ctypes
import ctypes.util
import fcntl
import inspect
import json
import os
import platform
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

EXIT_PASS = 0
EXIT_FAIL = 1
EXIT_SKIP = 77

SCREEN_WIDTH = 1600
SCREEN_HEIGHT = 1000
SCREEN_DEPTH = 24

# GTK's double-click time and distance in the settings the cases' editors read. Its own 400 ms is too short for a loaded
# machine: the two presses of a double click arrived further apart and were taken as two single ones (#1223). The
# harness waits this long out before a press which is to be a click of its own (see _wait_out_double_click)
DOUBLE_CLICK_MILLISECONDS = 1500
DOUBLE_CLICK_PIXELS = 5

HERE = os.path.dirname( os.path.abspath( __file__ ) )
REFERENCE_DIR = os.path.join( HERE, 'references' )

# The tools a case needs. A machine without them skips every case, so that plain `ctest` still passes there.
REQUIRED_TOOLS = ( 'Xvfb', 'xdotool', 'import', 'compare', 'convert' )


class Skip( Exception ):
    """Raised when the machine cannot run the suite (missing tool, not Linux, editor not built)."""


class CaseFailure( Exception ):
    """Raised when a check of a case does not hold."""


# What the PCB editor prints, in the check mode the suite turns on (HistoryTextCheckEachEdit), when its kept history
# text differs from a fresh format of the board after an edit (#897)
HISTORY_TEXT_DIFFERENCE = 'kictium: history text differs from a fresh format'


def history_text_differences( log_paths ):
    """The lines of the editor logs at log_paths that report a history text difference, in order."""
    lines = []

    for path in log_paths:
        with open( path, 'r', errors = 'replace' ) as handle:
            lines += [ line.rstrip( '\n' ) for line in handle if HISTORY_TEXT_DIFFERENCE in line ]

    return lines


def check_history_text( log_dir ):
    """
    Raise CaseFailure, quoting the first report, when an editor the case started (every one logs to a *.log file in
    log_dir) found its kept history text differing from a fresh format of the board after an edit: some change to the
    board reached the file but told the history text nothing (#897).
    """
    log_paths = sorted( os.path.join( log_dir, name ) for name in os.listdir( log_dir ) if name.endswith( '.log' ) )
    differences = history_text_differences( log_paths )

    if differences:
        more = ' (and %d more)' % ( len( differences ) - 1 ) if len( differences ) > 1 else ''
        raise CaseFailure( "the PCB editor's kept history text differed from a fresh format of the board after an "
                           'edit: ' + differences[0] + more )


def check_prerequisites():
    """Raise Skip unless this is Linux and every tool the suite needs is on the PATH."""
    if platform.system() != 'Linux':
        raise Skip( 'the UI smoke suite runs on Linux only' )

    missing = [ tool for tool in REQUIRED_TOOLS if shutil.which( tool ) is None ]

    if missing:
        raise Skip( 'missing tools: ' + ', '.join( missing ) )


# Every wait's timeout is multiplied by this, for a slow build (a sanitizer build is two to three times slower):
# KICAD_UI_TIME_SCALE=3 triples every timeout. Intervals are not scaled, only how long a wait may last.
TIME_SCALE = float( os.environ.get( 'KICAD_UI_TIME_SCALE', '1' ) or 1 )

# No wait gives up sooner than this many seconds (before TIME_SCALE). A wait polls a condition and returns the moment
# it holds, so a long limit costs nothing when the machine is quiet; a short one fails a case when a heavily loaded
# machine takes a while over a dialog or a window, which is not a defect of the editor.
MINIMUM_WAIT = 60.0

# The longest long-press time the editors take. A left press starts it, and a drag whose first move is not handled
# within the editor's own 500 ms is a long press: drag() waits for a quiet editor between the two, which on a loaded
# machine takes longer, and the press then selected what lay under it before the drag began (#1223)
LONG_PRESS_MILLISECONDS = 10000

# The router's time budget for one move, in milliseconds, with its limit lifted (write_settings)
ROUTER_TIME_LIMIT_MS = 1000000


def wait_for( condition, timeout, description, interval = 0.1 ):
    """Poll condition() until it returns something truthy, and return that. Raise CaseFailure after timeout seconds."""
    timeout = max( timeout, MINIMUM_WAIT ) * TIME_SCALE
    deadline = time.monotonic() + timeout
    value = condition()

    while not value:
        if time.monotonic() > deadline:
            raise CaseFailure( 'timed out after %.0f s waiting for %s' % ( timeout, description ) )

        time.sleep( interval )
        value = condition()

    return value


class TraceFollower:
    """
    The new lines of a growing log (the editor's trace) since the follower was made or last asked, so that a loop can
    watch the log every millisecond without reading it all again.
    """

    def __init__( self, path ):
        self.path = path
        self.partial = ''

        try:
            self.offset = os.path.getsize( path )
        except OSError:
            self.offset = 0

    def new_lines( self ):
        try:
            with open( self.path, 'r', errors = 'replace' ) as handle:
                handle.seek( self.offset )
                text = handle.read()
                self.offset = handle.tell()
        except OSError:
            return []

        lines = ( self.partial + text ).split( '\n' )
        self.partial = lines.pop()
        return lines


class SchedulingDelay:
    """
    How long the processes it watches have spent runnable but waiting for a processor, which is what another job on
    the machine costs them: /proc/<pid>/task/<pid>/schedstat counts it for a thread (its second field, nanoseconds),
    and a thread blocked on a lock or asleep does not accrue it. A wall time that a case judges (how long the editor
    took to handle a pointer move) holds the neighbor's share of the processors in it; this is read every few
    milliseconds on a thread of its own, and between() gives the share that fell in an interval, so that the case can
    judge the rest. Each process is watched by its main thread (the editor's interface thread, the X server's loop, the
    sender of the moves). Where the kernel gives no such file the watch is empty, nothing is subtracted, and a limit
    is judged as it was before.

    The editor's other threads are watched too, when worker_pids names it: the canvas is drawn by the software
    rasterizer's worker threads (llvmpipe-0 to -7), and the interface thread waits for the slowest of them, so a
    neighbor's job that keeps those eight from a processor holds a move up although no thread of the interface was
    ever runnable. The share of a wait that those threads cost is the longest delay any one of them accrued in it
    (they run side by side and the interface thread waits for the last), not their sum.
    """

    SAMPLE_INTERVAL = 0.002

    def __init__( self, pids, worker_pids = () ):
        self.pids = list( pids )
        self.worker_pids = list( worker_pids )
        self.times = []
        self.samples = []
        self.worker_samples = []
        self.runs = []
        self.is_running = False
        self.thread = None

    @staticmethod
    def delay_of( pid ):
        """The nanoseconds the process's main thread has spent runnable and not running, or None when unreadable."""
        try:
            with open( '/proc/%d/task/%d/schedstat' % ( pid, pid ), 'r' ) as handle:
                return int( handle.read().split()[1] )
        except ( OSError, IndexError, ValueError ):
            return None

    @staticmethod
    def run_of( pid ):
        """The nanoseconds the process's main thread has run, or 0 when unreadable."""
        try:
            with open( '/proc/%d/task/%d/schedstat' % ( pid, pid ), 'r' ) as handle:
                return int( handle.read().split()[0] )
        except ( OSError, IndexError, ValueError ):
            return 0

    def _total( self ):
        values = [ self.delay_of( pid ) for pid in self.pids ]
        return sum( value for value in values if value is not None ), any( value is not None for value in values )

    def _workers( self ):
        """The delay of each thread of the worker processes that is not the process's main thread, by thread id."""
        delays = {}

        for pid in self.worker_pids:
            try:
                tasks = os.listdir( '/proc/%d/task' % pid )
            except OSError:
                continue

            for task in tasks:
                if task == str( pid ):
                    continue

                try:
                    with open( '/proc/%d/task/%s/schedstat' % ( pid, task ), 'r' ) as handle:
                        delays[( pid, task )] = int( handle.read().split()[1] )
                except ( OSError, IndexError, ValueError ):
                    pass

        return delays

    def _sample_loop( self ):
        while self.is_running:
            total, _ = self._total()
            self.times.append( time.monotonic_ns() )
            self.samples.append( total )
            self.worker_samples.append( self._workers() )
            self.runs.append( self.run_of( self.worker_pids[0] ) if self.worker_pids else 0 )
            time.sleep( self.SAMPLE_INTERVAL )

    def __enter__( self ):
        _, is_readable = self._total()

        if is_readable:
            self.is_running = True
            self.thread = threading.Thread( target = self._sample_loop, daemon = True )
            self.thread.start()

        return self

    def __exit__( self, exc_type, exc, traceback ):
        self.is_running = False

        if self.thread:
            self.thread.join()

    def at( self, when ):
        """The cumulative delay at a monotonic time in nanoseconds, between the two samples that surround it."""
        count = min( len( self.times ), len( self.samples ) )
        index = bisect.bisect_left( self.times, when, 0, count )

        if index == 0:
            return self.samples[0]

        if index >= count:
            return self.samples[count - 1]

        before, after = self.times[index - 1], self.times[index]
        return self.samples[index - 1] + ( self.samples[index] - self.samples[index - 1] ) \
               * ( when - before ) / max( after - before, 1 )

    def between( self, start, end ):
        """The nanoseconds of delay that the watched processes accrued from start to end (monotonic nanoseconds)."""
        if len( self.samples ) < 2 or len( self.times ) < 2:
            return 0

        return max( 0, self.at( end ) - self.at( start ) )

    def unexplained( self, start, end ):
        """
        The nanoseconds of the wait from start to end that neither a neighbor's job nor the editor's own work explains:
        the wait less the delay of the watched main threads and less the longest delay any one worker thread accrued
        (the interface thread waits for the slowest of them), but never less than the time the editor's interface thread
        was running (its own work is not a neighbor's doing, and the workers' delay must not hide it). A hold of the
        interface thread by a lock or a sleep, with the workers not delayed, stays whole.
        """
        wait = end - start
        explained = self.between( start, end ) + self.worker_delay_between( start, end )
        return max( 0, wait - explained, self.run_between( start, end ) )

    def run_between( self, start, end ):
        """The nanoseconds the editor's interface thread ran from start to end."""
        count = min( len( self.times ), len( self.runs ) )

        if not self.worker_pids or count < 2:
            return 0

        first = self.runs[min( bisect.bisect_left( self.times, start, 0, count ), count - 1 )]
        last = self.runs[min( bisect.bisect_left( self.times, end, 0, count ), count - 1 )]
        return max( 0, last - first )

    def worker_delay_between( self, start, end ):
        """The longest delay any one worker thread accrued from start to end, in nanoseconds."""
        count = min( len( self.times ), len( self.worker_samples ) )

        if not self.worker_pids or count < 2:
            return 0

        first = self.worker_samples[min( bisect.bisect_left( self.times, start, 0, count ), count - 1 )]
        last = self.worker_samples[min( bisect.bisect_left( self.times, end, 0, count ), count - 1 )]
        return max( [ delay - first.get( thread, delay ) for thread, delay in last.items() ] + [ 0 ] )


class ThreadStates:
    """
    What the editor's threads were doing while a move waited (#998). thread_states.py samples them every 10 ms as a
    process of its own, so that its reads never hold this interpreter's lock while the harness sends the moves whose
    waits it measures: each thread's state, faults and running time, the kernel function and system call the interface
    thread (and any thread asleep uninterruptibly) waits in, and the pressure and memory events of the editor's control
    group. It reads nothing that takes the editor's address-space lock. The sampler is ended by its own handle when the
    block ends, however it ends, and hands its samples back then. RECKLESS_UI_THREAD_STATES=0 turns it off.

    report() says it for an interval: the interface thread's states in order, then each other thread that ran over a
    millisecond, slept uninterruptibly or faulted, with those that began or ended within the interval marked so.

    page_wait_between() gives the part of an interval in which the interface thread waited for one of its pages to be
    read from the disk, which another job's reads and writes make long.
    """

    def __init__( self, pid ):
        self.pid = pid
        self.samples = []
        self.process = None
        self.output = None

    def __enter__( self ):
        if os.environ.get( 'RECKLESS_UI_THREAD_STATES', '1' ) == '0' or not os.path.isdir( '/proc/%d/task' % self.pid ):
            return self

        handle, self.output = tempfile.mkstemp( prefix = 'thread-states-', suffix = '.json' )
        os.close( handle )
        sampler = os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), 'thread_states.py' )
        self.process = subprocess.Popen( [ sys.executable, sampler, str( self.pid ), self.output ],
                                         preexec_fn = die_with_harness() )
        return self

    def __exit__( self, exc_type, exc, traceback ):
        if not self.process:
            return

        try:
            self.process.terminate()
            self.process.wait( 10 )

            with open( self.output, 'r' ) as handle:
                self.samples = json.load( handle )
        except ( subprocess.TimeoutExpired, OSError, ValueError ):
            self.samples = []
        finally:
            _stop_process( self.process )

            try:
                os.unlink( self.output )
            except OSError:
                pass

    def page_wait_between( self, start, end ):
        """
        The nanoseconds from start to end (monotonic nanoseconds) which the interface thread slept for a page read from
        the disk: uninterruptible and outside any system call (-1), in a run of samples over which its major faults went
        up. A thread that reads or syncs a file is inside a system call, and one that waits for a lock or sleeps is
        interruptible or takes no major fault, so none of those counts. Only the time between two such samples counts,
        so up to a sample's interval at each end of the run stays in the wait that is judged.
        """
        main = str( self.pid )
        waited = 0
        index = 0

        def is_waiting( number ):
            values = self.samples[number][1].get( main )
            return bool( values ) and values[1] == 'D' and values[6] == '-1'

        def major_faults( number ):
            values = self.samples[number][1].get( main ) if 0 <= number < len( self.samples ) else None
            return values[3] if values else None

        while index < len( self.samples ):
            if not is_waiting( index ):
                index += 1
                continue

            first = index

            while index < len( self.samples ) and is_waiting( index ):
                index += 1

            # the kernel counts a major fault when it has been served
            before, after = major_faults( first - 1 ), major_faults( index )

            if before is not None and after is not None and after > before:
                waited += max( 0, min( end, self.samples[index - 1][0] ) - max( start, self.samples[first][0] ) )

        return waited

    def report( self, start, end ):
        """What the threads did from start to end (monotonic nanoseconds), widened by a sample at each side."""
        times = [ sample[0] for sample in self.samples ]
        first = max( 0, bisect.bisect_left( times, start ) - 1 )
        last = min( len( self.samples ) - 1, bisect.bisect_right( times, end ) )

        if not self.samples or last <= first:
            return 'no thread samples'

        window = self.samples[first:last + 1]
        main = str( self.pid )

        # The interface thread's states in order, a run of the same state and wait told once with its count
        runs = []

        for _, threads, _ in window:
            values = threads.get( main )
            label = '%s %s %s' % ( values[1], values[5] or '-', values[6] or '-' ) if values else 'gone'

            if runs and runs[-1][0] == label:
                runs[-1][1] += 1
            else:
                runs.append( [ label, 1 ] )

        parts = [ 'interface thread: ' + ', '.join( '%s x%d' % ( label, count ) for label, count in runs ) ]

        # Every thread seen in the window, from its first sample in it to its last: one that was not in the first
        # sample began within it (its figures count from its start), one that is not in the last ended within it
        seen = {}

        for _, threads, _ in window:
            for tid, values in threads.items():
                seen.setdefault( tid, [ values, values, [] ] )[1] = values

                if values[1] == 'D':
                    seen[tid][2].append( '%s %s' % ( values[5], values[6] ) )

        for tid, ( earliest, latest, blocked ) in sorted( seen.items(), key = lambda entry: int( entry[0] ) ):
            began = tid not in window[0][1]
            ended = tid not in window[-1][1]
            base = [ 0 ] * 5 if began else earliest
            ran = ( latest[4] - base[4] ) / 1e6
            minor, major = latest[2] - base[2], latest[3] - base[3]

            if ran > 1.0 or major or blocked or began or ended or ( tid == main and minor ):
                when = ' (began and ended in it)' if began and ended else ' (began in it)' if began else \
                       ' (ended in it, last figures)' if ended else ''
                parts.append( '%s %s%s: ran %.1f ms, faults %d minor %d major%s' % (
                        tid, latest[0], when, ran, minor, major,
                        ', uninterruptible in ' + '; '.join( sorted( set( blocked ) ) ) if blocked else '' ) )

        group_before, group_after = window[0][2], window[-1][2]
        moved = [ '%s +%d' % ( name, group_after[name] - group_before.get( name, 0 ) ) for name in sorted( group_after )
                  if group_after[name] != group_before.get( name, 0 ) ]
        parts.append( 'group: ' + ( ', '.join( moved ) if moved else 'no pressure or memory events' ) )

        return '; '.join( parts )


# PR_SET_PDEATHSIG, from <sys/prctl.h>: the signal the kernel sends a process when the thread that started it ends
PR_SET_PDEATHSIG = 1
# Yama's "this process and its descendants may trace me" (linux/prctl.h)
PR_SET_PTRACER = 0x59616d61

_libc = ctypes.CDLL( ctypes.util.find_library( 'c' ), use_errno = True ) if sys.platform.startswith( 'linux' ) else None


def die_with_harness():
    """
    A Popen preexec_fn for every process the harness starts (Xvfb, the editor, the project manager). It has the kernel
    kill the child when the harness ends however it ends: a SIGKILL, which a canceled CI job ends in, runs none of the
    harness's own cleanup, and the children would otherwise be re-parented to init and keep their memory for days.
    The signal is sent when the thread that started the child ends, so every such Popen runs on the main thread. A
    harness that died while the child was being forked has already gone, so the child checks for that and leaves.

    It also lets the harness and its descendants trace the child, for record_stacks(): where Yama restricts tracing to a
    process's ancestors (Ubuntu's default), a debugger the harness starts is the child's sibling and is refused. The
    permission outlives exec, and a kernel without Yama ignores the call.
    """
    harness = os.getpid()

    def in_child():
        if _libc is None:
            return

        _libc.prctl( PR_SET_PDEATHSIG, signal.SIGKILL, 0, 0, 0 )
        _libc.prctl( PR_SET_PTRACER, harness, 0, 0, 0 )

        if os.getppid() != harness:
            os._exit( 1 )

    return in_child


def _read_proc( path ):
    try:
        with open( path, 'r', errors = 'replace' ) as handle:
            return handle.read().strip()
    except OSError:
        return '?'


def _thread_lines( pid ):
    """One line for each thread of pid: its id, name, state, processor ticks and the kernel function it sleeps in."""
    lines = []

    for thread in sorted( os.listdir( '/proc/%d/task' % pid ), key = int ):
        base = '/proc/%d/task/%s/' % ( pid, thread )
        # after the name's closing parenthesis: the state first, the user and system ticks twelfth and thirteenth
        fields = _read_proc( base + 'stat' ).rpartition( ')' )[2].split()
        ticks = '%s+%s' % ( fields[11], fields[12] ) if len( fields ) > 12 else '?'
        lines.append( 'thread %s %s: state %s, ticks %s, in %s'
                      % ( thread, _read_proc( base + 'comm' ), fields[0] if fields else '?', ticks,
                          _read_proc( base + 'wchan' ) ) )

    return lines


def record_stacks( pid, path, timeout = 90 ):
    """
    Write to path what each thread of process pid is doing: first its state from /proc, then, where gdb is installed,
    its call stack. For a failure that is already being reported, so it never raises: it returns path, or None when
    nothing could be written, and what it could not read is said in the file.
    """
    try:
        with open( path, 'w' ) as out:
            # read before gdb attaches, which stops every thread
            out.write( '\n'.join( _thread_lines( pid ) ) + '\n\n' )
            out.flush()
            debugger = shutil.which( 'gdb' )

            if not debugger:
                out.write( 'no call stacks: gdb is not installed\n' )
                return path

            # nothing from the user's gdb settings, and no symbol download from a server
            command = [ debugger, '-nx', '-batch', '-iex', 'set debuginfod enabled off', '-iex', 'set pagination off',
                        '-p', str( pid ), '-ex', 'thread apply all backtrace 64' ]

            try:
                subprocess.run( command, stdin = subprocess.DEVNULL, stdout = out, stderr = subprocess.STDOUT,
                                timeout = timeout, preexec_fn = die_with_harness() )
            except subprocess.TimeoutExpired:
                out.write( '\ngdb was stopped after %.0f s\n' % timeout )

        return path
    except Exception as error:  # whatever goes wrong here must not take the place of the failure being reported
        print( 'the stacks were not recorded: %s' % error )
        return None


def _stop_process( process, timeout = 5.0 ):
    """Stop exactly the process we started, by pid: SIGTERM, then SIGKILL if it is still there after timeout."""
    if process is None or process.poll() is not None:
        return

    try:
        process.terminate()
        process.wait( timeout )
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
    except ProcessLookupError:
        pass


# the settings files that are not named for their program: the symbol editor's and the footprint editor's
SETTINGS_FILE_NAMES = { 'symbol_editor': 'sch_symbol', 'fpedit': 'pcb_footprint', 'footprint_editor': 'pcb_footprint' }


def program_name( build_dir, editor ):
    """
    The file name of a program in this build tree, from its short name (docs/reckless/kictium-release.md, decision 2):
    kicad becomes kictium, kicad-cli becomes kictium-cli, and sch, pcb and the rest become kictium-sch, kictium-pcb and
    the rest (issue #450).
    """
    if editor == 'kicad':
        return 'kictium'

    if editor == 'kicad-cli':
        return 'kictium-cli'

    return 'kictium-' + editor


def settings_file_name( editor ):
    """The name of an editor's settings file in the configuration directory, from its short name."""
    return SETTINGS_FILE_NAMES.get( editor, editor ) + '.json'


class CanvasTop( tuple ):
    """
    A region ( x, y, width, height ) of the PCB editor that hangs from the top edge of the canvas (the heads-up display,
    the old-format bar), given as it was measured when the canvas began 104 pixels down. The session moves it down by how
    far the canvas's top is from there now.
    """

    def __new__( cls, x, y, width, height ):
        return super().__new__( cls, ( x, y, width, height ) )


def case_folders_parent():
    """
    The folder which holds each case's own folder. A case which types a full path makes GTK's file chooser list and
    sort every folder along that path while the editor waits, so none of them may be one that others fill, above all
    the temporary folder: with a few thousand files left there the editor was busy for more than a minute on a loaded
    machine (#1223). Hence the user's cache folder, which is also the user's own (no other user's folder of the same
    name can be in the way), short enough for the path of a Unix socket, and in no git repository, which the editors
    would search upward from a project and find from a build tree. Its name holds no "kic":
    case_kictium_isolation.py takes such a name in the real home's cache for the editor's doing.
    """
    cache = os.environ.get( 'XDG_CACHE_HOME' ) or os.path.join( os.path.expanduser( '~' ), '.cache' )
    return os.path.join( os.path.abspath( cache ), 'eda-ui-cases' )


def _lock_folder( path, operation ):
    """A descriptor of the folder holding the flock named, which lasts until it is closed or the process ends."""
    descriptor = os.open( path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW )

    try:
        fcntl.flock( descriptor, operation )
    except OSError:
        os.close( descriptor )
        raise

    return descriptor


def make_case_folder( parent ):
    """
    Make a case's own folder and return ( its path, the lock which says that its case is alive ). A case removes its
    folder itself; one which was killed outright leaves it behind, unlocked, and the next case to start removes it, so
    that the parent holds little. The parent's lock keeps one case from removing another's folder before it is locked.
    """
    os.makedirs( parent, mode = 0o700, exist_ok = True )
    parent_lock = _lock_folder( parent, fcntl.LOCK_EX )

    try:
        for name in os.listdir( parent ):
            stale = os.path.join( parent, name )

            try:
                stale_lock = _lock_folder( stale, fcntl.LOCK_EX | fcntl.LOCK_NB )
            except OSError:
                continue  # its case is alive, or this is no folder

            shutil.rmtree( stale, ignore_errors = True )
            os.close( stale_lock )

        folder = tempfile.mkdtemp( prefix = 'case-', dir = parent )
        return folder, _lock_folder( folder, fcntl.LOCK_EX )
    finally:
        os.close( parent_lock )


class UiSession:
    """
    One scratch environment: a private Xvfb, a scratch configuration and a copy of a demo project, and (after
    launch) one running editor. Use it as a context manager so that cleanup always runs.
    """

    # The editor name maps to the program, the window title that shows it is up, and the demo file it opens.
    EDITORS = {
        'pcb': ( 'pcb', r'PCB Editor', 'pic_programmer.kicad_pcb' ),
        'sch': ( 'sch', r'Schematic Editor', 'pic_programmer.kicad_sch' ),
    }

    def __init__( self, case_name, build_dir, source_dir, output_dir = None, demo = 'pic_programmer' ):
        self.case_name = case_name
        self.build_dir = os.path.abspath( build_dir )
        self.source_dir = os.path.abspath( source_dir )
        self.demo = demo
        self.output_dir = os.path.abspath( output_dir or os.path.join( self.build_dir, 'qa', 'tests', 'ui', 'output' ) )
        self.update_references = os.environ.get( 'KICAD_UI_UPDATE_REFERENCES', '' ) not in ( '', '0' )
        self.xvfb = None
        self.editor = None
        self.traced_editor_pid = None    # set by a case that starts its editor under a tracer
        self.window_id = None
        self.display = None

        # The PCB editor checks its kept history text after every edit, and the case fails on a difference (#897). A
        # case that times the interface thread turns it off before it starts an editor, since the check formats the
        # whole board there
        self.is_history_text_checked = True
        self.work_dir = None
        self.work_dir_lock = None
        self.log_dir = None
        self.env = None
        self.last_presses = []  # the last two button presses the harness made: ( button, x, y, time.monotonic() )
        self.captures = []
        self.stack_records = 0  # how many of this case's expired waits have recorded the editor's threads
        self.picture_failures = []
        self.picture_checks = {}  # how many times check_picture has checked each name in this case

        # Settings a case adds to the editors' kicad_advanced file, name to value, before it starts an editor
        self.advanced_settings = {}

    # -- lifecycle ------------------------------------------------------------------------------------------------

    def __enter__( self ):
        check_prerequisites()
        os.makedirs( self.output_dir, exist_ok = True )
        self.work_dir, self.work_dir_lock = make_case_folder( case_folders_parent() )

        # The editors' and the X server's logs go to memory where the machine has it (#998). The editor writes a trace
        # line every few milliseconds from its interface thread, and on a disk another job fills with writes the kernel
        # holds a writer for up to seconds (dirty-page throttling): the timing cases then measured their own tracing.
        # The project, its history and the settings stay on the disk, so what the editor itself writes still meets it
        self.log_dir = self.work_dir

        if os.path.isdir( '/dev/shm' ) and os.access( '/dev/shm', os.W_OK ):
            self.log_dir = tempfile.mkdtemp( prefix = 'kicad-ui-%s-logs-' % self.case_name, dir = '/dev/shm' )

        self._start_xvfb()
        self._build_environment()
        return self

    def __exit__( self, exc_type, exc, traceback ):
        is_failing = exc_type is not None or bool( self.picture_failures )

        if is_failing and getattr( self, 'editor_log', None ) and os.path.exists( self.editor_log ):
            kept = os.path.join( self.output_dir, self.case_name + '.editor.log' )
            shutil.copyfile( self.editor_log, kept )
            print( 'editor log: ' + kept )

        if exc_type is not None and issubclass( exc_type, CaseFailure ):
            self._keep_failure_screen()

        self.cleanup()
        return False

    def _keep_failure_screen( self ):
        """
        Save the screen as it is when a case fails, and print its windows: a wait that runs out says what it did not
        see, and this says what was there instead. Nothing here may hide the failure itself.
        """
        if not self.xvfb or self.xvfb.poll() is not None:
            return

        try:
            path = os.path.join( self.output_dir, self.case_name + '.failure.png' )

            with open( path, 'wb' ) as handle:
                handle.write( self.grab() )

            print( 'screen at the failure: ' + path )
            print( 'windows at the failure: %r' % ( self.mapped_windows(), ) )
        except ( CaseFailure, OSError, subprocess.SubprocessError ) as error:
            print( 'the screen at the failure was not kept: %s' % error )

    def cleanup( self ):
        """Kill the editor and the Xvfb this session started, by pid, and remove the scratch directory."""
        _stop_process( self.editor )
        _stop_process( self.xvfb )
        self.editor = None
        self.xvfb = None

        for directory in ( self.log_dir, self.work_dir ):
            if directory and os.path.isdir( directory ):
                shutil.rmtree( directory, ignore_errors = True )

        if self.work_dir_lock is not None:
            os.close( self.work_dir_lock )
            self.work_dir_lock = None

    def _start_xvfb( self ):
        """
        Start the private Xvfb, again if it dies on the way up: two servers started at the same moment (this suite's
        cases and another job's) can pick the same display number, and the loser exits.
        """
        # Servers of different cases (and of other jobs on the machine) start one at a time: a lock file in the
        # temporary directory is held until the server accepts connections and has taken its display number. The lock
        # is per user: in a sticky /tmp another user's file cannot be opened (fs.protected_regular), and a CI runner's
        # jobs all run as one user. Between users, the retries below cover a clash of display numbers.
        lock_path = os.path.join( tempfile.gettempdir(), 'kicad-ui-xvfb-start-%d.lock' % os.getuid() )

        with open( lock_path, 'w' ) as lock:
            fcntl.flock( lock, fcntl.LOCK_EX )

            for attempt in range( 8 ):
                try:
                    self._start_xvfb_once()
                    return
                except CaseFailure:
                    _stop_process( self.xvfb )
                    self.xvfb = None

                    if attempt == 7:
                        raise

                    time.sleep( 0.5 + attempt * 0.5 )

    def _xvfb_log_tail( self ):
        try:
            with open( os.path.join( self.log_dir, 'xvfb.log' ), 'r', errors = 'replace' ) as handle:
                return ' | '.join( line.strip() for line in handle.read().splitlines()[-3:] )
        except OSError:
            return ''

    def _start_xvfb_once( self ):
        read_end, write_end = os.pipe()
        command = [ 'Xvfb', '-displayfd', str( write_end ), '-screen', '0',
                    '%dx%dx%d' % ( SCREEN_WIDTH, SCREEN_HEIGHT, SCREEN_DEPTH ),
                    '-nolisten', 'tcp', '-noreset', '+extension', 'GLX' ]

        self.xvfb = subprocess.Popen( command, pass_fds = ( write_end, ), stdin = subprocess.DEVNULL,
                                      preexec_fn = die_with_harness(), stdout = subprocess.DEVNULL,
                                      stderr = open( os.path.join( self.log_dir, 'xvfb.log' ), 'ab' ) )
        os.close( write_end )

        try:
            # Xvfb picks a free display number itself and writes it once it is ready to accept clients. It writes the
            # digits and the newline as two separate write calls, so a read can return the digits alone: read until the
            # newline (or the end of the stream, if Xvfb dies first). Closing this end between the two writes makes the
            # second one fail and Xvfb exit with "Cannot write display number to fd".
            deadline = time.monotonic() + 20
            received = b''

            while not received.endswith( b'\n' ):
                ready, _, _ = select.select( [ read_end ], [], [], max( 0, deadline - time.monotonic() ) )

                if not ready:
                    raise CaseFailure( 'Xvfb did not report a display within 20 s' )

                chunk = os.read( read_end, 32 )

                if not chunk:
                    break

                received += chunk

            line = received.decode().strip()
        finally:
            os.close( read_end )

        if not line.isdigit():
            raise CaseFailure( 'Xvfb reported no display number (%r), exit code %s' % ( line, self.xvfb.poll() ) )

        self.display = ':' + line

        # The number is written once the server listens, but under load the first clients can still be refused: wait
        # until a client really connects.
        probe_environment = dict( os.environ, DISPLAY = self.display )

        def accepts_connections():
            if self.xvfb.poll() is not None:
                raise CaseFailure( 'Xvfb exited with code %s: %s' % ( self.xvfb.returncode, self._xvfb_log_tail() ) )

            return subprocess.run( [ 'xdotool', 'getdisplaygeometry' ], env = probe_environment, stdin = subprocess.DEVNULL,
                                   stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL ).returncode == 0

        wait_for( accepts_connections, 30, 'Xvfb to accept connections', interval = 0.2 )

    def _build_environment( self ):
        home = os.path.join( self.work_dir, 'home' )
        self.config_home = os.path.join( self.work_dir, 'config' )
        self.documents_home = os.path.join( self.work_dir, 'documents' )
        cache_home = os.path.join( self.work_dir, 'cache' )
        data_home = os.path.join( self.work_dir, 'data' )
        temporary_home = os.path.join( self.work_dir, 'tmp' )

        for path in ( home, self.config_home, self.documents_home, cache_home, data_home, temporary_home ):
            os.makedirs( path, exist_ok = True )

        env = {}

        # Keep only what the toolkits need to find their libraries, then point everything else into the scratch tree.
        # DISPLAY and WAYLAND_DISPLAY are never inherited: the suite never touches the real display. WXTRACE passes
        # through so a run can name KiCad's trace masks; their lines reach the editor log only from a build where
        # wxLogTrace is live (not one built with NDEBUG, as CI's RelWithDebInfo is).
        for name in ( 'PATH', 'LD_LIBRARY_PATH', 'ASAN_OPTIONS', 'UBSAN_OPTIONS', 'LSAN_OPTIONS', 'WXTRACE' ):
            if name in os.environ:
                env[name] = os.environ[name]

        env.update( {
            'DISPLAY': self.display,
            'HOME': home,
            'XDG_CONFIG_HOME': os.path.join( home, '.config' ),
            'XDG_DATA_HOME': data_home,
            'XDG_CACHE_HOME': cache_home,
            'XDG_RUNTIME_DIR': home,
            # a private temporary directory too: cases run side by side (ctest -j), and the editors, the toolkits and
            # the sanitizers' logs must not share /tmp's names
            'TMPDIR': temporary_home,
            # No session bus, and none auto-launched: GTK under the case's Xvfb would start a dbus-daemon that outlives
            # the case (one per case, piling up under ctest -j), which can in turn activate the document portal and
            # mount a FUSE file system in the cache directory. Nothing in the suite needs a bus.
            'DBUS_SESSION_BUS_ADDRESS': 'unix:path=' + os.path.join( home, 'no-bus' ),
            'KICAD_CONFIG_HOME': self.config_home,
            'KICAD_DOCUMENTS_HOME': self.documents_home,
            'KICAD_CACHE_HOME': cache_home,
            'KICAD_USER_TEMPLATE_DIR': os.path.join( data_home, 'templates' ),
            # software OpenGL, and the Mesa GLX even where a vendor driver is installed
            'LIBGL_ALWAYS_SOFTWARE': '1',
            'GALLIUM_DRIVER': 'llvmpipe',
            '__GLX_VENDOR_LIBRARY_NAME': 'mesa',
            # a fixed toolkit look and locale
            'GDK_BACKEND': 'x11',
            'GTK_THEME': 'Adwaita',
            'GTK_OVERLAY_SCROLLING': '0',
            'GSETTINGS_BACKEND': 'memory',
            'NO_AT_BRIDGE': '1',
            'LANG': 'C.UTF-8',
            'LC_ALL': 'C.UTF-8',
            'LANGUAGE': 'en',
        } )

        self.env = env
        self._write_font_and_toolkit_configuration( home, cache_home )

    FONT_CONFIGURATION = '''<?xml version="1.0"?>
<!DOCTYPE fontconfig SYSTEM "urn:fontconfig:fonts.dtd">
<fontconfig>
  <!-- Only the house fonts the build ships: no system font is listed, so every machine resolves the same faces. -->
  <dir>{fonts}</dir>
  <cachedir>{cache}</cachedir>
  <!-- Fixed-width family names land on the fixed-width house face; any other family falls back to the serif face. -->
  <match target="pattern">
    <test name="family" qual="any"><string>monospace</string></test>
    <edit name="family" mode="prepend" binding="strong"><string>Monaspace Xenon</string></edit>
  </match>
  <match target="pattern">
    <test name="family" qual="any"><string>Monospace</string></test>
    <edit name="family" mode="prepend" binding="strong"><string>Monaspace Xenon</string></edit>
  </match>
  <match target="pattern">
    <edit name="family" mode="append_last"><string>Noto Serif</string></edit>
  </match>
  <!-- Fixed rendering, as a desktop would configure it -->
  <match target="font">
    <edit name="antialias" mode="assign"><bool>true</bool></edit>
    <edit name="hinting" mode="assign"><bool>true</bool></edit>
    <edit name="hintstyle" mode="assign"><const>hintslight</const></edit>
    <edit name="rgba" mode="assign"><const>none</const></edit>
    <edit name="autohint" mode="assign"><bool>false</bool></edit>
    <edit name="lcdfilter" mode="assign"><const>lcddefault</const></edit>
  </match>
</fontconfig>
'''

    GTK_SETTINGS = '''[Settings]
gtk-theme-name=Adwaita
gtk-icon-theme-name=Adwaita
gtk-font-name=Noto Serif 10
gtk-cursor-theme-name=Adwaita
gtk-cursor-theme-size=24
gtk-application-prefer-dark-theme=false
gtk-enable-animations=false
gtk-cursor-blink=false
gtk-double-click-time=%d
gtk-double-click-distance=%d
gtk-xft-antialias=1
gtk-xft-hinting=1
gtk-xft-hintstyle=hintslight
gtk-xft-rgba=none
gtk-xft-dpi=98304
''' % ( DOUBLE_CLICK_MILLISECONDS, DOUBLE_CLICK_PIXELS )

    def _write_font_and_toolkit_configuration( self, home, cache_home ):
        """
        Make the editors' text and chrome the same on every machine: fontconfig sees only the house fonts the build
        ships (the fixed-width family names mapped onto the fixed-width one), and GTK reads a fixed theme, font and
        rendering settings, so the menu bar's system UI font no longer depends on what is installed.
        """
        fonts = os.path.join( self.source_dir, 'resources', 'fonts', 'house' )
        font_cache = os.path.join( cache_home, 'fontconfig' )
        os.makedirs( font_cache, exist_ok = True )
        font_configuration = os.path.join( self.work_dir, 'fonts.conf' )

        with open( font_configuration, 'w' ) as handle:
            handle.write( self.FONT_CONFIGURATION.format( fonts = fonts, cache = font_cache ) )

        gtk_directory = os.path.join( home, '.config', 'gtk-3.0' )
        os.makedirs( gtk_directory, exist_ok = True )

        with open( os.path.join( gtk_directory, 'settings.ini' ), 'w' ) as handle:
            handle.write( self.GTK_SETTINGS )

        self.env['FONTCONFIG_FILE'] = font_configuration

    # -- scratch configuration and project ------------------------------------------------------------------------

    def _version_directory( self ):
        header = os.path.join( self.build_dir, 'kicad_build_version.h' )

        with open( header, 'r' ) as handle:
            match = re.search( r'#define\s+KICAD_MAJOR_MINOR_VERSION\s+"([^"]+)"', handle.read() )

        if not match:
            raise CaseFailure( 'no KICAD_MAJOR_MINOR_VERSION in ' + header )

        return match.group( 1 )

    # The one table of screen positions the cases depend on. It assumes the Altium-style layout of the 1600x1000 window
    # (docs/reckless/altium-style.md): the Properties panel docked on the right edge (and the Appearance panel
    # beside it in the PCB editor, the Schematic Hierarchy on the left in the schematic editor), the toolbars along the
    # top, and the "created by an older version of KiCad" bar across the top of the canvas, because the demo files are
    # in an older format. The child widgets are not X windows, so their geometry cannot be asked of the server; what can
    # follow the layout does: a position given as an offset from the right or bottom edge is resolved against the
    # window's real size by position(). A change of layout is a change to this table and nowhere else.
    #
    # name: ( x, y ) from the left and top edge, or a negative x or y counted back from the right or bottom edge.
    POSITIONS = {
        'pcb': {
            'infobar_close': ( -590, 116 ),    # the red button at the right end of the bar
            'zoom_fit': ( 481, 45 ),           # the main toolbar's zoom-to-fit button
            'canvas_center': ( 800, 500 ),     # a point over the canvas, clear of the panels
            'footprint_click': ( 205, 320 ),   # inside the body of U3, clear of its pads and text, zoomed to fit
            'front_copper_tab': ( 130, 923 ),   # the F.Cu tab (top_layer on the demo board), first in the tab bar
            'bottom_copper_tab': ( 255, 923 ),  # the B.Cu tab of the layer tab bar under the canvas
            'search_box': ( 500, 821 ),         # the text box of the Search panel, docked under the canvas
            'view_selector': ( 1176, 666 ),     # the View choice (Kictium 2D presets) in the Appearance panel
            'messages_first_row': ( 300, 672 ),  # the first row of the Messages panel once it is shown under the canvas
            'menu_view': ( 103, 14 ),           # the View menu in the menu bar
            'menu_view_presets': ( 150, 585 ),  # the 2D View Presets entry of the View menu (Altium-style profile)
            'via_sketch': ( 17, 611 ),          # the Sketch Vias toggle of the toolbar down the canvas's left side
        },
        'sch': {
            'infobar_close': ( -351, 77 ),
            'zoom_fit': ( 553, 45 ),
            'canvas_center': ( 800, 500 ),
            'wire_point': ( 450, 360 ),        # on the long vertical wire at the left end of the VPP_ON net, zoomed to fit
            'symbol_click': ( 591, 299 ),      # on the body of op-amp U2A, zoomed to fit
            'value_click': ( 648, 430 ),       # on the value text "74HC125" of U2B, under its body, zoomed to fit
        },
    }

    # Regions ( x, y, width, height ) of the panels, resolved the same way; a negative x or y is the distance of the
    # region's far edge from the window's right or bottom edge.
    REGIONS = {
        'properties': ( -302, 66, 302, 215 ),   # the Properties panel's top, docked on the right
        'properties_panel_full': ( -542, 66, 542, 872 ),  # everything docked on the right, Properties included
        'pcb_board': ( 35, 105, 985, 515 ),       # the canvas, with the Messages panel shown under it
        'pcb_messages': ( 35, 625, 985, 300 ),    # the Messages panel, docked under the canvas
        'pcb_hud': CanvasTop( 38, 110, 400, 100 ),     # the heads-up display, at the canvas's top left
        'pcb_tab_bar': ( 36, 906, 984, 36 ),  # the layer tab bar under the canvas
        'pcb_right_panels': ( 1058, 66, 542, 872 ),  # Properties, Appearance and the selection filter
        'pcb_search_box': ( 35, 804, 955, 36 ),      # the Search panel's text box, docked under the canvas
        'pcb_board_pours': ( 60, 215, 500, 320 ),    # the board's top left, where copper, pours and silkscreen meet
        'pcb_view_presets_menu': ( 80, 550, 400, 80 ),  # the View menu's 2D View Presets entry and its submenu
        'sch_symbol_value': ( 520, 270, 200, 60 ),   # the value "74HC125" of U2A, drawn inside its body
        'sch_status_bar': ( 0, -24, 700, 24 ),       # the left of the status bar, where the messages are
        'sch_tool_message': ( -400, -24, 400, 24 ),  # the right of the status bar, where a tool's prompt is
        'pcb_tool_message': ( -400, -24, 400, 24 ),  # the right of the status bar, where a tool's prompt is
        'pcb_units': ( -500, -24, 400, 24 ),         # the units in the status bar, bottom right
        'pcb_tool_message': ( -420, -24, 420, 24 ),  # the tool message at the right end of the status bar
    }

    # The top of the PCB editor's canvas when the positions above were measured, before the document tabs put a strip over
    # it. A position that hangs from the canvas's top edge (the old-format bar) is given as measured and moved by how far
    # the canvas's top is from here now, which is read from the window, not assumed.
    PCBNEW_MEASURED_CANVAS_TOP = 104

    # The same for the schematic editor, whose canvas also lost its top rows to a strip, of sheet tabs
    MEASURED_CANVAS_TOP = { 'pcb': PCBNEW_MEASURED_CANVAS_TOP, 'sch': 65 }

    # The positions that hang from the top edge of the canvas
    CANVAS_TOP_ANCHORED = { ( 'pcb', 'infobar_close' ), ( 'sch', 'infobar_close' ) }

    def canvas_rectangle( self, window = None ):
        """
        The editor's drawing canvas as ( x, y, width, height ) in screen coordinates: the largest child X window of the
        editor's window, which is the GL canvas (the other widgets are not X windows of their own).
        """
        text = self._run( [ 'xwininfo', '-id', str( window or self.window_id ), '-children' ], check = False ).stdout.decode()
        best = None

        for found in re.finditer( r'(\d+)x(\d+)\+(-?\d+)\+(-?\d+)\s+\+(-?\d+)\+(-?\d+)', text ):
            width, height, _, _, x, y = ( int( value ) for value in found.groups() )

            if best is None or width * height > best[2] * best[3]:
                best = ( x, y, width, height )

        if best is None:
            raise CaseFailure( 'cannot read the canvas of the editor window from: ' + text.strip() )

        return best

    def canvas_shift( self, editor ):
        """How far down the editor's canvas is from where the positions were measured."""
        return self.canvas_rectangle()[1] - self.MEASURED_CANVAS_TOP[editor]

    def position( self, editor, name ):
        """A point of POSITIONS, with a negative coordinate counted back from the window's right or bottom edge."""
        x, y = self.POSITIONS[editor][name]
        width, height = self.window_size( self.window_id )

        if ( editor, name ) in self.CANVAS_TOP_ANCHORED:
            y += self.canvas_shift( editor )

        return ( x + width if x < 0 else x ), ( y + height if y < 0 else y )

    def region( self, name ):
        """A region of REGIONS, resolved against the window's size (a negative x or y counts from the far edge)."""
        x, y, width, height = self.REGIONS[name]
        window_width, window_height = self.window_size( self.window_id )
        resolved = ( x + window_width if x < 0 else x ), ( y + window_height if y < 0 else y ), width, height
        return CanvasTop( *resolved ) if isinstance( self.REGIONS[name], CanvasTop ) else resolved

    def write_settings( self, extra_common = None, extra_editor = None, editor = None ):
        """
        Write the fixed kicad_common.json (and the editor's own settings file with a fixed window), so that every run
        starts from the same state: the first-run questions are off, the window is
        full screen size at the origin.
        """
        version_directory = os.path.join( self.config_home, self._version_directory() )
        os.makedirs( version_directory, exist_ok = True )

        common = {
            'appearance': { 'use_icons_in_menus': True },
            'do_not_show_again': {
                'data_collection_prompt': True,
                'env_var_overwrite_warning': True,
                'migrate_wrl_prompt': True,
                'scaled_3d_models_warning': True,
                'update_check_prompt': True,
                'zone_fill_warning': True,
            },
            'system': { 'language': 'English', 'local_history_debounce': 0 },
            'auto_backup': { 'enabled': False },
            'session': { 'remember_open_files': False },
            # Auto pan is on in a new configuration (Altium's default), and a pointer parked near a canvas edge while a
            # part is carried would keep the view scrolling for ever: the cases fix it off, as before it was on
            'input': { 'auto_pan': False },
        }

        if extra_common:
            _merge( common, extra_common )

        with open( os.path.join( version_directory, 'kicad_common.json' ), 'w' ) as handle:
            json.dump( common, handle, indent = 2 )

        # The router's three wall-clock limits are lifted, so that a drag or a route comes out the same on a machine
        # that is slow, or busy with another job, as on a quiet one (#697): the budget of a whole move (the routing
        # setting shove_time_limit, 1 s; see below), and the walk-around's and the topology's timeouts (advanced
        # settings, 100 ms and 500 ms) at their maximums
        with open( os.path.join( version_directory, 'kicad_advanced' ), 'w' ) as handle:
            handle.write( 'PNSProcessClusterTimeout=10000\nFollowBranchTimeoutMs=5000\n' )
            handle.write( 'DisambiguationTime=%d\n' % LONG_PRESS_MILLISECONDS )

            if self.is_history_text_checked:
                handle.write( 'HistoryTextCheckEachEdit=1\n' )

            for name, value in self.advanced_settings.items():
                handle.write( '%s=%s\n' % ( name, value ) )

        # Empty but valid global library tables, or the first-run wizard opens over the editor.
        for table_file, table_type in ( ( 'sym-lib-table', 'sym_lib_table' ), ( 'fp-lib-table', 'fp_lib_table' ),
                                        ( 'design-block-lib-table', 'design_block_lib_table' ) ):
            with open( os.path.join( version_directory, table_file ), 'w' ) as handle:
                handle.write( '(%s\n  (version 7)\n)\n' % table_type )

        if editor:
            settings = { 'window': { 'maximized': False, 'size_x': SCREEN_WIDTH, 'size_y': SCREEN_HEIGHT,
                                     'pos_x': 0, 'pos_y': 0 } }

            # Board Insight's hover box draws itself over the board whenever the pointer rests, which would change
            # every picture taken with the pointer at rest: it is off unless a case turns it on. Live net highlighting
            # dims the board while Shift is held over a net, and for most of a second after, so a case that clicks with
            # Shift would take its picture mid-ramp: it is off too, unless a case turns it on.
            if editor in ( 'pcb', 'footprint_editor' ):
                settings[ 'aui' ] = { 'hover_on': False, 'live_highlight_on': False }

            if extra_editor:
                _merge( settings, extra_editor )

            with open( os.path.join( version_directory, settings_file_name( editor ) ), 'w' ) as handle:
                json.dump( settings, handle, indent = 2 )

        # The router reads its settings from the board editor's file, under tools.pns, whichever editor is started: the
        # project manager opens the board editor in its own process (#1151)
        router_path = os.path.join( version_directory, settings_file_name( 'pcb' ) )
        router_file = {}

        if os.path.exists( router_path ):
            with open( router_path, 'r' ) as handle:
                router_file = json.load( handle )

        router = router_file.setdefault( 'tools', {} ).setdefault( 'pns', {} )
        router.setdefault( 'shove_time_limit', ROUTER_TIME_LIMIT_MS )

        with open( router_path, 'w' ) as handle:
            json.dump( router_file, handle, indent = 2 )

        self.settings_directory = version_directory

    def read_common_settings( self ):
        with open( os.path.join( self.settings_directory, 'kicad_common.json' ), 'r' ) as handle:
            return json.load( handle )

    def read_editor_settings( self, editor ):
        with open( os.path.join( self.settings_directory, settings_file_name( editor ) ), 'r' ) as handle:
            return json.load( handle )

    def copy_demo( self ):
        """
        Copy the demo project into the scratch tree and return its directory. The original is never opened. Files an
        editor leaves beside a project (its local settings, backups, footprint cache and locks) are not copied: none is
        tracked, so a stray one in a checkout would make a local run differ from CI's (#971).
        """
        source = os.path.join( self.source_dir, 'demos', self.demo )

        if not os.path.isdir( source ):
            # a small project made for a case, kept beside the cases
            source = os.path.join( self.source_dir, 'qa', 'tests', 'ui', 'projects', self.demo )

        destination = os.path.join( self.work_dir, 'project', self.demo )
        local_files = shutil.ignore_patterns( '*.kicad_prl', '*-backups', 'fp-info-cache', '*.lck' )
        shutil.copytree( source, destination, ignore = local_files )
        return destination

    # -- launching ------------------------------------------------------------------------------------------------

    def stage_build_without_images( self, editor ):
        """
        A copy of the build tree's root, in the scratch directory, that holds everything an editor reads from its build
        root except resources/images.tar.gz, and the editor program in it; returns that program's path. An editor finds
        its stock data by walking up from its own file, so the copy of the program (the kiface it loads, which is large,
        and the libraries are reached by a link and by the build's own runpath) is what makes it read the copy.
        """
        program = program_name( self.build_dir, self.EDITORS[editor][0] )
        source = os.path.join( self.build_dir, editor )

        if not os.access( os.path.join( source, program ), os.X_OK ):
            raise Skip( editor + ' is not built in ' + self.build_dir )

        root = os.path.join( self.work_dir, 'build-without-images' )
        os.makedirs( os.path.join( root, editor ) )

        for name in os.listdir( self.build_dir ):
            if name not in ( editor, 'resources' ):
                os.symlink( os.path.join( self.build_dir, name ), os.path.join( root, name ) )

        os.makedirs( os.path.join( root, 'resources' ) )

        for name in os.listdir( os.path.join( self.build_dir, 'resources' ) ):
            if name != 'images.tar.gz':
                os.symlink( os.path.join( self.build_dir, 'resources', name ), os.path.join( root, 'resources', name ) )

        for name in os.listdir( source ):
            if name == program:
                shutil.copy2( os.path.join( source, name ), os.path.join( root, editor, name ) )
            else:
                os.symlink( os.path.join( source, name ), os.path.join( root, editor, name ) )

        return os.path.join( root, editor, program )

    def close_window( self, window ):
        """
        Ask a window to close, as a window manager does when its close button is pressed (WM_DELETE_WINDOW). The suite
        runs without a window manager, and no key a degraded editor still handles quits it. Raises Skip without python-xlib.
        """
        try:
            from Xlib import X, display, protocol
        except ImportError:
            raise Skip( 'python-xlib is missing, so a window cannot be asked to close' )

        connection = display.Display( self.display )
        target = connection.create_resource_object( 'window', int( window ) )
        protocols = connection.intern_atom( 'WM_PROTOCOLS' )
        delete = connection.intern_atom( 'WM_DELETE_WINDOW' )
        event = protocol.event.ClientMessage( window = target, client_type = protocols,
                                              data = ( 32, [ delete, X.CurrentTime, 0, 0, 0 ] ) )
        target.send_event( event, event_mask = X.NoEventMask )
        connection.flush()
        connection.sync()
        connection.close()

    def launch( self, editor, extra_common = None, extra_editor = None, project_file = None, executable = None ):
        """
        Write the configuration, copy the demo, start the editor on its demo file and wait for its window. The program
        is the build tree's own unless executable names another (stage_build_without_images).
        """
        program, title_pattern, demo_file = self.EDITORS[editor]
        executable = executable or os.path.join( self.build_dir, editor, program_name( self.build_dir, program ) )

        if not os.access( executable, os.X_OK ):
            raise Skip( editor + ' is not built in ' + self.build_dir )

        self.editor_name = editor
        self.write_settings( extra_common, extra_editor, editor )
        self.project_directory = self.copy_demo()
        self.project_path = os.path.join( self.project_directory, project_file or demo_file )

        # An editor that dies before it has a window because it could not reach the display (a loaded machine) is
        # started again, up to three times; any other early exit is a failure.
        for attempt in range( 3 ):
            log = open( os.path.join( self.log_dir, editor + '.log' ), 'wb' )
            self.editor = subprocess.Popen( [ executable, self.project_path ], env = self.env, stdin = subprocess.DEVNULL,
                                            stdout = log, stderr = subprocess.STDOUT, cwd = self.project_directory,
                                            preexec_fn = die_with_harness() )
            self.editor_log = log.name

            try:
                self.window_id = wait_for( lambda: self._find_main_window( title_pattern ), 90,
                                           'the %s window' % editor )
                break
            except CaseFailure:
                with open( self.editor_log, 'r', errors = 'replace' ) as handle:
                    is_display_failure = 'Unable to initialize GTK' in handle.read()

                if self.editor.poll() is None or not is_display_failure or attempt == 2:
                    raise

                print( 'the editor could not reach the display, starting it again' )
            finally:
                log.close()

        self.wait_idle()
        return self.window_id

    def start_editor( self, editor, is_infobar_shown = True, **kwargs ):
        """
        Launch an editor and bring it to a known state: the old-format bar closed, the pointer over the canvas, and the
        drawing zoomed to fit (so a click at a fixed position lands on the same thing in every run).
        """
        self.launch( editor, **kwargs )

        if is_infobar_shown:
            self.close_infobar( editor )

        # Zoom to fit with the toolbar's own button: the key for it is not stock KiCad's (Home pans to the cursor)
        self.zoom_to_fit( editor )
        self.move( *self.position( editor, 'canvas_center' ) )
        self.wait_idle()

    def zoom_to_fit( self, editor ):
        """Zoom to fit with the toolbar's own button, and put the drawing where the positions were measured."""
        self.click( *self.position( editor, 'zoom_fit' ) )
        self.restore_measured_view( editor )

    def restore_measured_view( self, editor ):
        """
        Put the fitted drawing where it was when the positions were measured. The document tabs shrink the PCB editor's
        canvas from the top, so a fit centers the drawing lower by half of that, with the same scale; a pan of that many
        pixels up (the right button's drag) puts every object back at the position the cases name, and the cases need not
        know the strip is there.
        """
        pan = ( self.canvas_shift( editor ) + 1 ) // 2

        if pan <= 0:
            return

        # The pointer goes back to where it was, so that a picture taken after shows it as it would without the pan
        parked = self.pointer()
        x, y = self.position( editor, 'canvas_center' )
        self.drag( x, y, x, y - pan, button = 3 )
        self.move( *parked )
        self.wait_idle()

    # The color of the "older version" bar across the top of the canvas, read 100 pixels left of its close button.
    INFOBAR_COLOR = ( 59, 57, 54 )

    def close_infobar( self, editor ):
        """
        Close the "older version" bar. A loaded machine can draw the bar after the window looks settled, and a click
        on its close button before that lands on the canvas and selects whatever is under it, so wait for the bar to be
        drawn, click, and wait for it to go.
        """
        def is_bar_drawn():
            # Measured anew each time: the canvas moves down while a slow editor is still laying out its toolbars
            x, y = self.position( editor, 'infobar_close' )
            seen = self.pixel( x - 100, y )
            return all( abs( seen[i] - self.INFOBAR_COLOR[i] ) <= 2 for i in range( 3 ) )

        wait_for( is_bar_drawn, 30, 'the old-format bar to be drawn', interval = 0.2 )
        self.wait_idle()
        x, y = self.position( editor, 'infobar_close' )
        self.click( x, y )
        wait_for( lambda: self.pixel( x - 100, y ) != self.INFOBAR_COLOR, 30, 'the old-format bar to close',
                  interval = 0.2 )
        self.wait_idle()

    @property
    def editor_pid( self ):
        """The editor's process, whose work wait_idle() watches: the child, where the case started it under a tracer."""
        return self.traced_editor_pid or self.editor.pid

    def _find_main_window( self, title_pattern ):
        if self.editor.poll() is not None:
            raise CaseFailure( 'the editor exited with code %s before its window appeared' % self.editor.returncode )

        for window in self.search_windows( title_pattern ):
            width, height = self.window_size( window )

            if width >= 800 and height >= 600:
                return window

        return None

    # The most processor time, in clock ticks (10 ms), the editor may use between two captures of wait_idle() and still
    # count as idle: an idle editor's timers use a tick or two over half a second, one that is redrawing or handling a
    # queued key uses far more.
    IDLE_CPU_TICKS = 3

    # The most expired waits of one case that record the editor's threads: each record can take gdb a while
    STACK_RECORDS = 3

    def editor_cpu_ticks( self ):
        """The processor time, in clock ticks, that the editor process (all its threads) has used so far, or None."""
        try:
            with open( '/proc/%d/stat' % self.editor_pid, 'r' ) as handle:
                fields = handle.read().rsplit( ')', 1 )[1].split()

            return int( fields[11] ) + int( fields[12] )
        except ( AttributeError, OSError, IndexError, ValueError ):
            return None

    @staticmethod
    def is_editor_idle( before, after ):
        """Whether the editor ran or waited for a processor for no more than a tick between two readings."""
        return before is None or after is None or after - before <= 10_000_000

    def editor_busy_nanoseconds( self ):
        """
        The time the editor's threads have spent running or runnable (waiting for a processor) so far, summed, or None.
        A thread that has work but gets almost no processor, on a machine another job keeps busy, uses few clock ticks
        (editor_cpu_ticks) while it is far from idle: the time it waits for a processor is what shows it. The
        interface thread that waits for its drawing threads to finish is itself asleep, and only those show that the
        editor has not finished.
        """
        total = 0
        is_read = False

        try:
            for task in os.listdir( '/proc/%d/task' % self.editor_pid ):
                try:
                    with open( '/proc/%d/task/%s/schedstat' % ( self.editor_pid, task ), 'r' ) as handle:
                        fields = handle.read().split()

                    total += int( fields[0] ) + int( fields[1] )
                    is_read = True
                except ( OSError, IndexError, ValueError ):
                    pass
        except ( AttributeError, OSError ):
            return None

        return total if is_read else None

    def editor_unread_input_bytes( self ):
        """
        How many bytes the editor's sockets hold that it has not read yet (the X server's events, the pointer moves and
        keys the harness sent, wait in the editor's connection until it reads them). A starved editor on a loaded
        machine has used almost no processor time while input sits unread, so processor time alone cannot say it has
        caught up; this can. None when the editor's process or the `ss` tool is not there to ask.
        """
        if self.editor is None or shutil.which( 'ss' ) is None:
            return None

        listing = self._run( [ 'ss', '-xnpH' ], check = False ).stdout.decode( errors = 'replace' )
        unread = 0

        for line in listing.splitlines():
            columns = line.split()

            if len( columns ) > 2 and re.search( r'pid=%d,' % self.editor_pid, line ) and columns[2].isdigit():
                unread += int( columns[2] )

        return unread

    def _record_timeout_stacks( self, wait ):
        """
        Record what the editor's threads are doing for a wait that expired (record_stacks) and return the file's path,
        for the failure's message, or why there is none. A case can catch a failure and wait again, so each record has
        its own number, and a case keeps at most STACK_RECORDS of them.
        """
        # poll() also keeps a pid that has been given back to the system from being read
        if self.editor is None or self.editor.poll() is not None:
            return 'not recorded, the editor is not running'

        if self.stack_records >= self.STACK_RECORDS:
            return 'not recorded, the case has %d records already' % self.stack_records

        self.stack_records += 1
        name = '%s.%s.stacks-%d.txt' % ( self.case_name, wait, self.stack_records )
        return record_stacks( self.editor.pid, os.path.join( self.output_dir, name ) ) or 'not recorded'

    def _wait_for_editor( self, condition, timeout, description, interval, state ):
        """
        wait_for() for the waits on the editor's input and processor time. When one gives up it says which step of the
        case was waiting, what the editor was doing over the last interval (processor ticks, milliseconds its threads
        ran or waited to run, bytes of input it had not read) and leaves the screen as it was, so that an editor that
        is still working can be told from one that never read its input, and records the editor's threads
        (_record_timeout_stacks).
        """
        try:
            wait_for( condition, timeout, description, interval = interval )
        except CaseFailure as failure:
            frames = [ frame for frame in inspect.stack()[2:] if 'kicad_ui_harness' not in frame.filename ]
            step = '%s:%d %s' % ( os.path.basename( frames[0].filename ), frames[0].lineno, frames[0].function ) \
                if frames else 'unknown step'
            ticks, busy, unread = state.get( 'reading', ( None, None, None ) )
            path = os.path.join( self.output_dir, '%s.quiet_timeout.actual.png' % self.case_name )

            with open( path, 'wb' ) as handle:
                handle.write( self.grab( None ) )

            self.captures.append( path )
            threads = self._record_timeout_stacks( 'quiet_timeout' )
            raise CaseFailure( '%s (step %s; over the last %.2f s the editor used %s ticks, its threads ran or waited '
                               '%s ms, %s bytes of input were unread; screen: %s; threads: %s)'
                               % ( failure, step, interval, ticks, 'unknown' if busy is None else '%.1f' % busy,
                                   unread, path, threads ) )

    def wait_editor_quiet( self, interval = 0.25, quiet_intervals = 2, timeout = 60 ):
        """
        Wait until the editor has used (almost) no processor time over several intervals in a row. The editor reads the
        pointer's position when it handles a click or a drag, not when the event was sent, so on a loaded machine a
        click sent before the editor has caught up with the move before it, or a move sent before it has handled the
        press, acts at the wrong place. A no-op when the editor's process cannot be read.
        """
        state = { 'last': self.editor_cpu_ticks(), 'busy': self.editor_busy_nanoseconds(), 'quiet': 0 }

        if state['last'] is None:
            return

        def is_quiet():
            ticks = self.editor_cpu_ticks()
            busy = self.editor_busy_nanoseconds()
            unread = self.editor_unread_input_bytes()
            is_caught_up = not unread
            state['reading'] = ( ticks - state['last'], None if busy is None or state['busy'] is None
                                 else ( busy - state['busy'] ) / 1e6, unread )
            state['quiet'] = state['quiet'] + 1 if ticks - state['last'] <= 1 and is_caught_up \
                and self.is_editor_idle( state['busy'], busy ) else 0
            state['last'] = ticks
            state['busy'] = busy
            return state['quiet'] >= quiet_intervals

        self._wait_for_editor( is_quiet, timeout, 'the editor to finish what it was sent', interval, state )

    def wait_input_handled( self, interval = 0.05, timeout = 60 ):
        """
        Wait until the editor has taken in what the harness has sent so far: nothing waits unread in its sockets and it
        is not working through it (two polls in a row, a moment apart). Call it between the steps of a pointer path:
        the editor reads the pointer's moves in whatever batches it gets round to, and a starved editor on a loaded
        machine merges a whole path into one jump, so what depends on the path (a drag's start, a snap, whether a
        press and release count as a click or a drag) comes out differently from the same steps on a quiet one.
        Returns at once when the editor's process cannot be read.
        """
        state = { 'last': self.editor_cpu_ticks(), 'busy': self.editor_busy_nanoseconds(), 'quiet': 0 }

        if state['last'] is None:
            return

        def is_handled():
            ticks = self.editor_cpu_ticks()
            busy = self.editor_busy_nanoseconds()
            unread = self.editor_unread_input_bytes()
            state['reading'] = ( ticks - state['last'], None if busy is None or state['busy'] is None
                                 else ( busy - state['busy'] ) / 1e6, unread )
            state['quiet'] = state['quiet'] + 1 if ticks - state['last'] <= 1 and not unread \
                and self.is_editor_idle( state['busy'], busy ) else 0
            state['last'] = ticks
            state['busy'] = busy
            return state['quiet'] >= 2

        self._wait_for_editor( is_handled, timeout, 'the editor to take in the pointer and keys it was sent', interval,
                               state )

    def wait_idle( self, region = None, timeout = 60, interval = 0.5, equal_captures = 3 ):
        """
        Wait until the screen (or a region of it) is the same over several captures in a row, a short interval apart,
        and the editor is not busy. A panel can fill in a moment after the canvas has stopped moving, so one equal pair
        is not enough; and a loaded machine can leave the screen unchanged for seconds while the editor is still
        working through a queued key or click, so the editor's processor time must also be still (it is not a
        condition when the editor's process cannot be read). A wait that gives up records the editor's threads
        (_record_timeout_stacks).
        """
        history = []
        ticks = []

        def is_stable():
            history.append( self.grab( region ) )
            ticks.append( self.editor_cpu_ticks() )
            del history[:-equal_captures]
            del ticks[:-equal_captures]

            if len( history ) < equal_captures or any( picture != history[0] for picture in history ):
                return False

            if self.editor_unread_input_bytes():
                return False

            return None in ticks or ticks[-1] - ticks[0] <= self.IDLE_CPU_TICKS * ( equal_captures - 1 )

        try:
            wait_for( is_stable, timeout, 'the screen to stop changing', interval = interval )
        except CaseFailure as failure:
            raise CaseFailure( '%s (threads: %s)' % ( failure, self._record_timeout_stacks( 'idle_timeout' ) ) )

    # -- the project manager --------------------------------------------------------------------------------------

    # The launcher buttons of the project manager's window, which the update commands between the schematic and the PCB
    # editor need: they exist only when both editors run in the manager's process.
    MANAGER_LAUNCHERS = { 'sch': ( 552, 60 ), 'pcb': ( 552, 176 ) }

    def launch_in_manager( self, editor, mutate = None, extra_common = None ):
        """
        Start the project manager on a copy of the demo project, open an editor from it and return its window. The
        copy is changed by mutate( project_directory ) first, so that the two documents differ, and the common settings
        are the fixed ones with extra_common merged in.
        """
        manager = os.path.join( self.build_dir, 'kicad', program_name( self.build_dir, 'kicad' ) )

        if not os.access( manager, os.X_OK ):
            raise Skip( 'the project manager is not built in ' + self.build_dir )

        # the manager's own window is fixed too, so that its launcher buttons are where MANAGER_LAUNCHERS says
        for name in ( 'kicad', *self.EDITORS ):
            self.write_settings( extra_common, None, name )

        self.project_directory = self.copy_demo()
        self.project_path = os.path.join( self.project_directory, 'pic_programmer.kicad_pro' )

        if mutate:
            mutate( self.project_directory )

        log = open( os.path.join( self.log_dir, 'kicad.log' ), 'wb' )
        self.editor = subprocess.Popen( [ manager, self.project_path ], env = self.env, stdin = subprocess.DEVNULL,
                                        stdout = log, stderr = subprocess.STDOUT, cwd = self.project_directory,
                                        preexec_fn = die_with_harness() )
        self.editor_log = log.name

        def manager_window():
            if self.editor.poll() is not None:
                raise CaseFailure( 'the project manager exited with code %s' % self.editor.returncode )

            found = [ w[0] for w in self.mapped_windows()
                      if re.search( r'Kictium \d+\.\d+$', w[1] ) and w[4] >= 800 ]
            return found[0] if found else None

        manager_id = wait_for( manager_window, 90, 'the project manager window' )
        self.wait_idle()
        self.dismiss_error_dialogs()
        self.click( *self.MANAGER_LAUNCHERS[editor] )

        title_pattern = self.EDITORS[editor][1]

        def editor_window():
            self.dismiss_error_dialogs()
            return self.find_window( title_pattern, 800 )

        self.window_id = wait_for( editor_window, 90, 'the %s window' % editor, interval = 0.5 )
        self.editor_name = editor
        self.wait_idle()
        self.manager_id = manager_id
        return self.window_id

    def open_other_editor( self, editor ):
        """
        With the project manager and one editor up (launch_in_manager), open the other editor from the manager's
        launcher, and return its window. The editor that was up stays where it is, and this one is on top; the manager
        is raised for the click and left under both.
        """
        title_pattern = self.EDITORS[editor][1]

        self.raise_window( self.manager_id )
        self.wait_idle()
        self.click( *self.MANAGER_LAUNCHERS[editor] )

        def editor_window():
            self.dismiss_error_dialogs()
            return self.find_window( title_pattern, 800 )

        window = wait_for( editor_window, 90, 'the %s window' % editor, interval = 0.5 )
        self.raise_window( window )
        self.wait_idle()
        return window

    # The menu bar's strip: it tells which editor is on top, since the two are told apart by their menus ("Design" and
    # "Reports" in the schematic editor, "Route" in the PCB editor)
    MENU_STRIP = ( 0, 0, 600, 28 )

    def launch_pair( self, extra_common = None ):
        """
        The schematic editor and the PCB editor in one process, under the project manager (they send each other the
        selection by express mail, which needs that), both with the old-format bar closed and the pointer clear of the
        canvas. The PCB editor is on top, with the focus. Returns ( schematic window, PCB window ). activate() puts
        either one forward.
        """
        schematic = self.launch_in_manager( 'sch', extra_common = extra_common )
        self.close_infobar( 'sch' )

        # The editor fitted the sheet when it opened under the strip of sheet tabs, which centers the drawing lower than
        # where the positions were measured; a click at a pin's measured position lands on the next pin otherwise
        self.restore_measured_view( 'sch' )

        pcb = self.open_other_editor( 'pcb' )
        self.window_id = pcb
        self.editor_name = 'pcb'
        self.close_infobar( 'pcb' )

        # The editor fitted the board when it opened; the drawing goes where the positions were measured
        self.restore_measured_view( 'pcb' )

        self.windows = { 'sch': schematic, 'pcb': pcb }
        self.menu_strips = {}

        for editor in ( 'sch', 'pcb' ):
            self.activate( editor )
            self.menu_strips[editor] = self.grab( self.MENU_STRIP )

        return schematic, pcb

    def activate( self, editor ):
        """Put one of the pair of editors on top and give it the focus; the next keys and clicks are its."""
        window = self.windows[editor]
        self.raise_window( window )
        self.window_id = window
        self.editor_name = editor
        self.focus( window )
        self.wait_idle()

    def top_editor( self ):
        """Which of the pair of editors is on top: 'sch' or 'pcb', told by the menu bar."""
        strip = self.grab( self.MENU_STRIP )

        for editor, known in self.menu_strips.items():
            if strip == known:
                return editor

        raise CaseFailure( 'neither editor of the pair is on top' )

    def find_window( self, title_pattern, minimum_width = 0 ):
        """The id of the first mapped window whose title matches the regular expression, or None."""
        for window in self.mapped_windows():
            if re.search( title_pattern, window[1] ) and window[4] >= minimum_width:
                return window[0]

        return None

    def window_geometry( self, window ):
        """( x, y, width, height ) of a mapped window."""
        for found in self.mapped_windows():
            if found[0] == window:
                return found[2:]

        raise CaseFailure( 'window %d is not mapped' % window )

    # The smallest window, each way, that counts as a menu: over GTK's 1x1 helper windows, and under the shortest menu
    # there is (the footprint editor's Project menu, three entries, is 82 pixels high)
    MENU_SIZE = 40

    def popup_windows( self, known, size = MENU_SIZE ):
        """
        The mapped windows over `size` pixels each way that are not in known (the ids of mapped_windows() taken while no
        popup was up): a popup menu is a window of its own, so this lists the menus that are open now.
        """
        return [ window for window in self.mapped_windows() if window[0] not in known and window[4] > size
                 and window[5] > size ]

    def wait_for_popup( self, known, timeout = 15 ):
        """Wait for a popup menu to be open (see popup_windows) and return its windows."""
        return wait_for( lambda: self.popup_windows( known ), timeout, 'a popup menu to open' )

    def wait_for_popup_gone( self, known, timeout = 15 ):
        """Wait for every popup menu to be closed (see popup_windows)."""
        wait_for( lambda: not self.popup_windows( known ), timeout, 'the popup menu to close' )

    def open_menu( self, x, y, button = 1 ):
        """
        Click where a menu opens (a title of the menu bar, or with button 3 a context menu) and wait for the menu's own
        window: a screen that is still says nothing on a loaded machine, where it is also still before the menu is up.
        Fails, saying so, if no menu comes. Returns the ids of the windows that were mapped before the click, for
        wait_for_popup_gone().
        """
        known = { window[0] for window in self.mapped_windows() }
        self.click( x, y, button = button )

        try:
            self.wait_for_popup( known )
        except CaseFailure as failure:
            path = os.path.join( self.output_dir, '%s.menu_timeout.actual.png' % self.case_name )

            with open( path, 'wb' ) as handle:
                handle.write( self.grab( None ) )

            self.captures.append( path )
            titles = [ found[1] for found in self.mapped_windows() ]
            threads = self._record_timeout_stacks( 'menu_timeout' )
            raise CaseFailure( 'no menu came of the click with button %d at (%d, %d): %s (the pointer is at %r; '
                               'windows up: %r; screen: %s; threads: %s)'
                               % ( button, x, y, failure, self.pointer(), titles, path, threads ) )

        return known

    def click_menu_path( self, *points ):
        """
        Click a menu title, point at each submenu on the way and click the last entry, waiting after each step for the
        menu it opens to be up. A submenu is pointed at and not clicked: on a loaded machine a click on its entry can
        leave it closed for good (still closed 60 s later), and the click meant for an entry of it then closes the menus
        instead. The still screen of wait_idle() does not show this, and waiting longer after the click does not help
        (#1262).
        """
        known = self.open_menu( *points[0] )
        self.wait_idle()

        for depth, point in enumerate( points[1:], 2 ):
            if depth == len( points ):
                self.click( *point )
            else:
                self.move( *point )
                wait_for( lambda: len( self.popup_windows( known ) ) >= depth, 60,
                          'menu %d of the path to open' % depth )

            self.wait_idle()

    def dismiss_error_dialogs( self ):
        """
        Close the error boxes a build tree can raise (a data file that only an installation has): they are modal, and
        nothing about the case depends on them.
        """
        for window in self.mapped_windows():
            if window[1].endswith( 'Error' ):
                self.key( 'Return', window = window[0] )

    def windows_above( self, window ):
        """
        The viewable windows that lie over `window`, by the X server's stacking order: those after it among the root
        window's children (there is no window manager, so every top-level window is one) whose rectangle meets its own.
        """
        try:
            from Xlib import X, display, error
        except ImportError:
            raise Skip( 'python-xlib is missing, so the stacking order cannot be read' )

        connection = display.Display( self.display )

        try:
            children = connection.screen().root.query_tree().children
            ids = [ child.id for child in children ]

            if int( window ) not in ids:
                raise CaseFailure( 'window %d is not a top-level window of the display' % int( window ) )

            index = ids.index( int( window ) )
            below = children[index].get_geometry()
            above = []

            for child in children[index + 1:]:
                try:
                    attributes = child.get_attributes()
                    geometry = child.get_geometry()
                except ( error.BadWindow, error.BadDrawable ):
                    continue        # gone since the tree was read

                if ( attributes.map_state == X.IsViewable and attributes.win_class == X.InputOutput
                     and geometry.x < below.x + below.width and below.x < geometry.x + geometry.width
                     and geometry.y < below.y + below.height and below.y < geometry.y + geometry.height ):
                    above.append( child.id )

            return above
        finally:
            connection.close()

    def raise_window( self, window ):
        """
        Put a window on top, and return once the X server has it there: there is no window manager to do it. A case
        that raises a window must not then wait for the picture to change, since the window may have been on top.
        """
        state = { 'above': [] }

        def is_on_top():
            self._run( [ 'xdotool', 'windowraise', str( window ) ], check = False )
            state['above'] = self.windows_above( window )
            return not state['above']

        try:
            wait_for( is_on_top, 15, 'window %d to be on top' % int( window ) )
        except CaseFailure as failure:
            raise CaseFailure( '%s (windows over it: %r)'
                               % ( failure, [ self.window_title( above ) for above in state['above'] ] ) )

    def wait_for_window( self, title_pattern, timeout = 60 ):
        """Wait for a window whose title matches, put it on top and return its id."""
        def appeared():
            self.dismiss_error_dialogs()
            return self.find_window( title_pattern )

        try:
            window = wait_for( appeared, timeout, 'a window titled %r' % title_pattern, interval = 0.5 )
        except CaseFailure as failure:
            # Leave the screen and the titles of the windows that are up, so that a window that never came can be told
            # from one that came under another title, or one hidden behind another
            path = os.path.join( self.output_dir, '%s.window_timeout.actual.png' % self.case_name )

            with open( path, 'wb' ) as handle:
                handle.write( self.grab( None ) )

            self.captures.append( path )
            titles = [ found[1] for found in self.mapped_windows() ]
            raise CaseFailure( '%s (windows up: %r; screen: %s)' % ( failure, titles, path ) )

        self.raise_window( window )
        return window

    # -- xdotool --------------------------------------------------------------------------------------------------

    def _run( self, command, check = True, timeout = 30 ):
        result = subprocess.run( command, env = self.env, stdin = subprocess.DEVNULL, stdout = subprocess.PIPE,
                                 stderr = subprocess.PIPE, timeout = timeout * TIME_SCALE )

        if check and result.returncode != 0:
            raise CaseFailure( '%s failed (%d): %s' % ( ' '.join( command ), result.returncode,
                                                         result.stderr.decode( errors = 'replace' ).strip() ) )

        return result

    def search_windows( self, title_pattern ):
        """
        Ids of the mapped windows whose title matches the regular expression, in xdotool's POSIX extended syntax: it has
        no Perl classes such as \\d, which never match there, so a pattern with one is refused rather than left to time
        out (#934).
        """
        if re.search( r'\\[dDwWsS]', title_pattern ):
            raise CaseFailure( 'the window title pattern %r uses a Perl class, which xdotool does not have: '
                               'use [0-9] and the like' % title_pattern )

        result = self._run( [ 'xdotool', 'search', '--onlyvisible', '--name', title_pattern ], check = False )
        return [ int( line ) for line in result.stdout.decode().split() ]

    def window_size( self, window ):
        result = self._run( [ 'xdotool', 'getwindowgeometry', '--shell', str( window ) ], check = False )
        values = dict( line.split( '=', 1 ) for line in result.stdout.decode().split() if '=' in line )
        return int( values.get( 'WIDTH', 0 ) ), int( values.get( 'HEIGHT', 0 ) )

    def window_title( self, window = None ):
        result = self._run( [ 'xdotool', 'getwindowname', str( window or self.window_id ) ], check = False )
        return result.stdout.decode( errors = 'replace' ).strip()

    def mapped_windows( self ):
        """Every mapped top-level window as ( id, title, x, y, width, height ), in stacking order."""
        windows = []

        for window in self.search_windows( '' ):
            geometry = self._run( [ 'xdotool', 'getwindowgeometry', '--shell', str( window ) ], check = False )
            values = dict( line.split( '=', 1 ) for line in geometry.stdout.decode().split() if '=' in line )

            if values:
                windows.append( ( window, self.window_title( window ), int( values['X'] ), int( values['Y'] ),
                                  int( values['WIDTH'] ), int( values['HEIGHT'] ) ) )

        return windows

    def focus( self, window = None ):
        self._run( [ 'xdotool', 'windowfocus', '--sync', str( window or self.window_id ) ], check = False )

    def key( self, *keys, delay_ms = 25, window = None, refocus = True ):
        """
        Press keys one after the other, with delay_ms between them (a fast typist is about 25). The window is given the
        focus first; pass refocus = False to type into a child window that has taken it (the in-place edit box), which
        a focus on the main window would take it back from.
        """
        if refocus:
            self.focus( window )

        # Not while a button is held: --clearmodifiers releases it, which ends the drag the key is pressed in (#1189)
        clear = [] if self.is_button_held() else [ '--clearmodifiers' ]
        self._run( [ 'xdotool', 'key' ] + clear + [ '--delay', str( delay_ms ) ] + list( keys ) )

    def is_button_held( self ):
        """Whether the X server has any of the pointer's buttons 1 to 5 down, whoever pressed it."""
        x11 = ctypes.CDLL( ctypes.util.find_library( 'X11' ) )
        x11.XOpenDisplay.restype = ctypes.c_void_p
        x11.XDefaultRootWindow.restype = ctypes.c_ulong
        x11.XDefaultRootWindow.argtypes = [ ctypes.c_void_p ]
        x11.XCloseDisplay.argtypes = [ ctypes.c_void_p ]
        x11.XQueryPointer.argtypes = [ ctypes.c_void_p, ctypes.c_ulong ] + [ ctypes.c_void_p ] * 7
        connection = x11.XOpenDisplay( self.display.encode() )

        if not connection:
            raise CaseFailure( 'cannot open the display %s to read the buttons' % self.display )

        try:
            root, child = ctypes.c_ulong(), ctypes.c_ulong()
            positions = [ ctypes.c_int() for _ in range( 4 ) ]
            mask = ctypes.c_uint()
            x11.XQueryPointer( connection, x11.XDefaultRootWindow( connection ), ctypes.byref( root ),
                               ctypes.byref( child ), *[ ctypes.byref( value ) for value in positions ],
                               ctypes.byref( mask ) )
        finally:
            x11.XCloseDisplay( connection )

        # Button1Mask to Button5Mask
        return bool( mask.value & 0x1f00 )

    def key_holding( self, modifiers, key, hold_ms = 400, window = None ):
        """
        Press a key while the modifiers stay down for hold_ms after it, so that a handler which asks the X server for
        the modifier state (wxGetKeyState) still sees it down however late it runs. key() releases the modifiers at
        once, which is what a quick typist does, but a slow machine then answers "no modifier" to such a handler and the
        case depends on timing. modifiers is a list such as [ 'ctrl', 'shift' ].
        """
        self.focus( window )

        for modifier in modifiers:
            self._run( [ 'xdotool', 'keydown', modifier ] )

        try:
            self._run( [ 'xdotool', 'key', key ] )
            time.sleep( hold_ms / 1000.0 )
        finally:
            for modifier in reversed( modifiers ):
                self._run( [ 'xdotool', 'keyup', modifier ] )

    def move( self, x, y, timeout = 5 ):
        """
        Move the pointer to ( x, y ) and return once it is there. This does not use `xdotool mousemove --sync`: that
        waits for the pointer to leave where it was, and a move to where the pointer already is never makes it leave,
        so it returns only when its own 15 s timeout runs out (#786). The pointer is read back instead, which also
        answers at once when it is there already. The move is sent again while the pointer is elsewhere: the editor
        warps the pointer itself (a zoom centers it), and a warp it handles after this move would otherwise keep it
        away (#854).
        """
        deadline = time.monotonic() + timeout * TIME_SCALE

        while True:
            self._run( [ 'xdotool', 'mousemove', str( x ), str( y ) ] )
            resend = time.monotonic() + 0.5

            while self.pointer() != ( x, y ) and time.monotonic() < resend:
                time.sleep( 0.02 )

            if self.pointer() == ( x, y ):
                return

            if time.monotonic() > deadline:
                raise CaseFailure( 'the pointer did not reach %d,%d: it is at %d,%d' % ( ( x, y ) + self.pointer() ) )

    def carry( self, start, end, steps = 5, pause = 0.1 ):
        """
        Move the pointer from start to end in steps, as a hand does, a moment apart, and wait for the whole screen to be
        still: the display carries the pointer's position and the board the part that follows it. (No move is repeated
        at the end to prompt the editor: snapping to pads depends on the path, so a pointer that went somewhere else
        and came back would leave the part in another place than the references' path does.)
        """
        for step in range( 1, steps + 1 ):
            self.move( start[0] + ( end[0] - start[0] ) * step // steps, start[1] + ( end[1] - start[1] ) * step // steps )
            time.sleep( pause )
            self.wait_input_handled()

        self.wait_idle()

    def wiggle( self, point ):
        """
        Move the pointer one pixel aside and back to point, waiting for the editor to take in each move. Two moves
        sent without a wait can reach the editor as one batch, whose net motion is none: the editor then sees no motion
        at all, and what a motion does (a snap to a pad, the heads-up display following the pointer) does not happen.
        """
        self.move( point[0] + 1, point[1] )
        self.wait_input_handled()
        self.move( *point )
        self.wait_input_handled()

    def pointer( self ):
        """
        Where the pointer is, as ( x, y ) screen coordinates. xdotool also looks up the window under the pointer, and
        fails with BadWindow when that window closes between the two requests (a list closing as the editor jumps), so
        that failure is asked again; any other is a failure of the case (#963).
        """
        for attempt in range( 10 ):
            result = self._run( [ 'xdotool', 'getmouselocation' ], check = False )
            error = result.stderr.decode( errors = 'replace' ).strip()

            if result.returncode == 0:
                break

            if 'BadWindow' not in error or attempt == 9:
                raise CaseFailure( 'xdotool getmouselocation failed (%d): %s' % ( result.returncode, error ) )

            time.sleep( 0.05 )

        match = re.search( r'x:(-?\d+) y:(-?\d+)', result.stdout.decode() )
        return int( match.group( 1 ) ), int( match.group( 2 ) )

    def click( self, x, y, button = 1, modifier = None ):
        """
        Click at a screen position. The window sits at the origin, so these are also window coordinates. A modifier
        key, such as 'shift', is held for the click.
        """
        self.move( x, y )
        self.wait_editor_quiet()

        if modifier:
            self._run( [ 'xdotool', 'keydown', modifier ] )

        try:
            self._wait_out_double_click( button, x, y )
            self._run( [ 'xdotool', 'click', str( button ) ] )
            self._record_press( button, x, y )
            self.wait_editor_quiet()
        finally:
            if modifier:
                self._run( [ 'xdotool', 'keyup', modifier ] )

    def double_click( self, x, y, button = 1 ):
        """Double-click at a screen position (two presses 80 ms apart)."""
        self.move( x, y )
        self._wait_out_double_click( button, x, y )
        self._run( [ 'xdotool', 'click', '--repeat', '2', '--delay', '80', str( button ) ] )
        self._record_press( button, x, y )
        self._record_press( button, x, y )

    def _record_press( self, button, x, y ):
        self.last_presses = self.last_presses[-1:] + [ ( button, x, y, time.monotonic() ) ]

    def _wait_out_double_click( self, button, x, y ):
        """
        Wait, before a press at ( x, y ), until GTK can no longer count it with the presses before it: it makes a
        double click of a press within the double-click time of the last one at that place, and a triple click of one
        within twice that time of the one before. So two click() calls on one place stay two clicks, and a click after
        a double click is no third one, however fast the machine is.
        """
        ready = 0.0

        for age, ( pressed_button, pressed_x, pressed_y, pressed_at ) in enumerate( reversed( self.last_presses ), 1 ):
            if ( pressed_button == button and abs( pressed_x - x ) <= DOUBLE_CLICK_PIXELS
                 and abs( pressed_y - y ) <= DOUBLE_CLICK_PIXELS ):
                ready = max( ready, pressed_at + age * DOUBLE_CLICK_MILLISECONDS / 1000.0 + 0.05 )

        time.sleep( max( 0.0, ready - time.monotonic() ) )

    def drag( self, x0, y0, x1, y1, button = 1, steps = 8, modifier = None ):
        """Press at ( x0, y0 ), move to ( x1, y1 ) in steps, and release. A modifier key, such as 'shift', is held."""
        self.move( x0, y0 )
        self.wait_editor_quiet()

        if modifier:
            self._run( [ 'xdotool', 'keydown', modifier ] )

        try:
            self._wait_out_double_click( button, x0, y0 )
            self._run( [ 'xdotool', 'mousedown', str( button ) ] )
            self._record_press( button, x0, y0 )
            self.wait_editor_quiet()

            for step in range( 1, steps + 1 ):
                self.move( x0 + ( x1 - x0 ) * step // steps, y0 + ( y1 - y0 ) * step // steps )
                time.sleep( 0.03 )
                self.wait_input_handled()

            # The editor asks the X server whether the button is still down when it handles a move, so a release that
            # comes before it has handled the moves turns the drag into a click (a right button's into a context menu)
            self.wait_idle( equal_captures = 2, interval = 0.3 )
            self._run( [ 'xdotool', 'mouseup', str( button ) ] )
            self.wait_editor_quiet()
        finally:
            if modifier:
                self._run( [ 'xdotool', 'keyup', modifier ] )

    # -- pictures -------------------------------------------------------------------------------------------------

    def grab( self, region = None ):
        """The screen (or the region ( x, y, width, height ) of it) as PNG bytes. The screen is the Xvfb framebuffer."""
        command = [ 'import', '-window', 'root' ]

        if region:
            if isinstance( region, CanvasTop ):
                region = ( region[0], region[1] + self.canvas_shift( self.editor_name ), region[2], region[3] )

            x, y, width, height = region
            command += [ '-crop', '%dx%d+%d+%d' % ( width, height, x, y ), '+repage' ]

        # Strip the creation date and the like, so equal pictures are equal bytes.
        command += [ '-strip', 'png:-' ]
        return self._run( command ).stdout

    def capture( self, name, region = None, settle = 0.0 ):
        """Wait for the screen to be stable, then save the region as <output>/<case>.<name>.actual.png and return it."""
        self.wait_idle( region )

        if settle:
            time.sleep( settle )

        path = os.path.join( self.output_dir, '%s.%s.actual.png' % ( self.case_name, name ) )

        with open( path, 'wb' ) as handle:
            handle.write( self.grab( region ) )

        self.captures.append( path )
        return path

    def compare_files( self, actual, reference, fuzz = 2.0, threshold = 0, masks = (), diff = None ):
        """
        Count the pixels that differ by more than fuzz percent between two PNGs of the same size, ignoring the mask
        rectangles ( x, y, width, height ). Returns the count; raises CaseFailure if the sizes differ.
        """
        if masks:
            actual_masked = os.path.join( self.work_dir, os.path.basename( actual ) + '.masked.png' )
            reference_masked = os.path.join( self.work_dir, os.path.basename( reference ) + '.masked.png' )
            draws = []

            for x, y, width, height in masks:
                draws += [ '-draw', 'rectangle %d,%d %d,%d' % ( x, y, x + width - 1, y + height - 1 ) ]

            for source, target in ( ( actual, actual_masked ), ( reference, reference_masked ) ):
                self._run( [ 'convert', source, '-fill', 'black' ] + draws + [ target ] )

            actual, reference = actual_masked, reference_masked

        command = [ 'compare', '-metric', 'AE', '-fuzz', '%s%%' % fuzz, actual, reference, diff or 'null:' ]
        result = self._run( command, check = False )

        # compare exits 0 for equal, 1 for different and 2 for an error (differing sizes among them)
        if result.returncode == 2:
            message = result.stderr.decode( errors = 'replace' ).strip()
            raise CaseFailure( 'cannot compare %s with %s: %s' % ( actual, reference, message ) )

        text = result.stderr.decode().split()
        return int( float( text[0] ) ) if text else 0

    # How long check_picture() keeps capturing a picture that differs from its reference before it fails the case.
    CHECK_SETTLE_TIME = 20.0

    def check_picture( self, name, region = None, fuzz = 2.0, threshold = 0, masks = () ):
        """
        Capture a region and compare it with references/<case>.<name>.png: at most `threshold` pixels may differ by
        more than `fuzz` percent. With KICAD_UI_UPDATE_REFERENCES=1 the reference is rewritten instead.
        On failure the actual picture and a diff picture stay beside the test output and their paths are printed.

        A picture that differs, or has no reference, does not stop the case: a capture changes nothing on the screen, so
        the case goes on and run_case fails it at the end, listing every such picture. One run then shows every picture
        a change moves, not only the first.

        A name checked again in the same case (the screen back as it was) compares with the same reference, but keeps
        its own pictures, <name>.check<k>, so a later check never overwrites or removes an earlier one's; and with
        KICAD_UI_UPDATE_REFERENCES=1 only the first check of a name writes the reference (#793).
        """
        reference = os.path.join( REFERENCE_DIR, '%s.%s.png' % ( self.case_name, name ) )
        check = self.picture_checks.get( name, 0 ) + 1
        self.picture_checks[ name ] = check
        stem = name if check == 1 else '%s.check%d' % ( name, check )
        is_writing_reference = self.update_references and check == 1

        # A canvas can finish a redraw a moment after the screen has looked still, and a loaded machine can be seconds
        # behind a key or a pointer move, so a picture that differs is captured again (after waiting for the screen to
        # settle) until it matches or CHECK_SETTLE_TIME has passed; a real difference stays a difference throughout.
        actual = None
        differing = None

        if not is_writing_reference and os.path.exists( reference ):
            deadline = time.monotonic() + self.CHECK_SETTLE_TIME * TIME_SCALE
            attempt = 0

            while True:
                actual = self.capture( stem, region )
                differing = self.compare_files( actual, reference, fuzz, threshold, masks )

                if differing <= threshold or time.monotonic() > deadline:
                    break

                time.sleep( min( 1.0 + attempt, 3.0 ) )
                attempt += 1

        if actual is None:
            actual = self.capture( stem, region )

        if is_writing_reference:
            os.makedirs( REFERENCE_DIR, exist_ok = True )
            self._run( [ 'convert', actual, '-strip', '-define', 'png:compression-level=9', reference ] )
            print( 'updated reference ' + reference )
            return

        if not os.path.exists( reference ):
            self._picture_failed( 'no reference %s (generate it with KICAD_UI_UPDATE_REFERENCES=1)' % reference )
            return

        diff = os.path.join( self.output_dir, '%s.%s.diff.png' % ( self.case_name, stem ) )

        # The loop above compared the picture already: only a picture that differs is compared again, for its diff
        if differing is None or differing > threshold:
            differing = self.compare_files( actual, reference, fuzz, threshold, masks, diff )

        if differing > threshold:
            self._picture_failed( '%s differs from its reference in %d pixels (allowed %d, fuzz %s%%)\n'
                                  '  actual:    %s\n  reference: %s\n  diff:      %s'
                                  % ( name, differing, threshold, fuzz, actual, reference, diff ) )
            return

        for leftover in ( diff, actual ):
            if os.path.exists( leftover ):
                os.remove( leftover )

        print( 'picture %s matches (%d pixels differ, allowed %d)' % ( name, differing, threshold ) )

    def _picture_failed( self, message ):
        """Record a picture that differs or has no reference, print it, and let the case go on."""
        self.picture_failures.append( message )
        print( 'FAIL: %s' % message, flush = True )

    def pixel( self, x, y ):
        """The ( red, green, blue ) of one screen pixel, each 0 to 255."""
        text = self._run( [ 'import', '-window', 'root', '-crop', '1x1+%d+%d' % ( x, y ), '+repage', '-depth', '8',
                            'txt:-' ] ).stdout.decode()
        found = re.search( r'\( *(\d+), *(\d+), *(\d+)', text.split( '\n', 1 )[-1] )

        if not found:
            raise CaseFailure( 'cannot read the pixel at %d,%d from: %s' % ( x, y, text.strip() ) )

        return tuple( int( value ) for value in found.groups() )

    def wait_for_pixel( self, x, y, color, description, timeout = 30, tolerance = 2 ):
        """
        Wait until the screen pixel is `color` ( within `tolerance` per channel ), the state a drawing reaches when the
        thing it shows has been applied, and return the color it settled on.
        """
        def has_color():
            seen = self.pixel( x, y )
            return seen if all( abs( seen[i] - color[i] ) <= tolerance for i in range( 3 ) ) else None

        return wait_for( has_color, timeout, '%s (pixel %d,%d to be %s)' % ( description, x, y, str( color ) ),
                         interval = 0.2 )

    def _region_pixels( self, region ):
        """The screen region ( x, y, width, height ) as bytes, three ( red, green, blue ) to a pixel, row by row."""
        x, y, width, height = region
        data = self._run( [ 'import', '-window', 'root', '-crop', '%dx%d+%d+%d' % ( width, height, x, y ), '+repage',
                            '-depth', '8', 'rgb:-' ] ).stdout

        if len( data ) != width * height * 3:
            raise CaseFailure( 'reading the region %s gave %d bytes, not %d' % ( str( region ), len( data ),
                                                                                   width * height * 3 ) )

        return data

    def _runs( self, region, color, minimum_length, tolerance, is_vertical ):
        x, y, width, height = region
        data = self._region_pixels( region )
        lines, length = ( width, height ) if is_vertical else ( height, width )
        runs = []

        for line in range( lines ):
            start = None

            for step in range( length + 1 ):
                column, row = ( line, step ) if is_vertical else ( step, line )
                offset = ( row * width + column ) * 3
                is_match = step < length and all( abs( data[ offset + channel ] - color[ channel ] ) <= tolerance
                                                  for channel in range( 3 ) )

                if is_match and start is None:
                    start = step
                elif not is_match and start is not None:
                    if step - start >= minimum_length:
                        runs.append( ( x + line, y + start, step - start ) if is_vertical
                                     else ( x + start, y + line, step - start ) )

                    start = None

        return runs

    def horizontal_runs( self, region, color, minimum_length, tolerance = 2 ):
        """
        The horizontal runs of `color` ( within `tolerance` per channel ) at least `minimum_length` pixels long in the
        screen region ( x, y, width, height ), as ( x, y, length ) in screen coordinates, top to bottom and then left to
        right. It finds a drawn mark, such as the underline of a notebook's selected tab, wherever the layout puts it.
        """
        return self._runs( region, color, minimum_length, tolerance, is_vertical = False )

    def vertical_runs( self, region, color, minimum_length, tolerance = 2 ):
        """
        The vertical runs of `color`, as horizontal_runs finds the horizontal ones: ( x, y, length ) with y the top,
        left to right and then top to bottom. It finds a list's rules between columns wherever their widths put them.
        """
        return self._runs( region, color, minimum_length, tolerance, is_vertical = True )

    def wait_for_change( self, region, baseline, timeout = 15, fuzz = 2.0 ):
        """Wait until the region no longer looks like the baseline picture (a path from capture())."""
        probe = os.path.join( self.work_dir, 'probe.png' )

        def has_changed():
            with open( probe, 'wb' ) as handle:
                handle.write( self.grab( region ) )

            return self.compare_files( probe, baseline, fuzz ) > 0

        try:
            wait_for( has_changed, timeout, 'the picture to change', interval = 0.2 )
        except CaseFailure:
            # leave the screen as it was when the wait gave up, to tell a change that never came from one in another place
            path = os.path.join( self.output_dir, '%s.change_timeout.actual.png' % self.case_name )

            with open( path, 'wb' ) as handle:
                handle.write( self.grab( None ) )

            self.captures.append( path )
            raise

    def wait_for_picture( self, region, expected, description, timeout = 30, fuzz = 2.0 ):
        """Wait until the region looks like the expected picture (a path from capture()): what it shows once done."""
        probe = os.path.join( self.work_dir, 'probe.png' )

        def is_shown():
            with open( probe, 'wb' ) as handle:
                handle.write( self.grab( region ) )

            return self.compare_files( probe, expected, fuzz ) == 0

        wait_for( is_shown, timeout, description, interval = 0.2 )

    def pictures_differ( self, first, second, fuzz = 2.0, threshold = 0, masks = () ):
        """True if two captures made in this run differ in more than `threshold` pixels."""
        return self.compare_files( first, second, fuzz, threshold, masks ) > threshold

    # -- checks ---------------------------------------------------------------------------------------------------

    def check( self, condition, message ):
        if not condition:
            raise CaseFailure( message )

    def wait_title( self, pattern, timeout = 15, window = None ):
        """Wait until the window's title matches the regular expression and return the title."""
        return wait_for( lambda: re.search( pattern, self.window_title( window ) ) and self.window_title( window ),
                         timeout, 'a title matching %r (last: %r)' % ( pattern, self.window_title( window ) ) )

    def wait_no_title( self, pattern, timeout = 15, window = None ):
        wait_for( lambda: not re.search( pattern, self.window_title( window ) ), timeout,
                  'a title not matching %r (last: %r)' % ( pattern, self.window_title( window ) ) )


def relative_luminance( color ):
    """The WCAG relative luminance of an ( red, green, blue ) color of 0 to 255 per channel."""
    def linear( channel ):
        value = channel / 255.0
        return value / 12.92 if value <= 0.03928 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = ( linear( channel ) for channel in color )
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast_ratio( first, second ):
    """The WCAG contrast ratio, 1 to 21, of two ( red, green, blue ) colors: a ratio of luminances, so it is the
    lightness that tells them apart, never the hue."""
    lighter, darker = sorted( ( relative_luminance( first ), relative_luminance( second ) ), reverse = True )
    return ( lighter + 0.05 ) / ( darker + 0.05 )


def _merge( target, source ):
    for key, value in source.items():
        if isinstance( value, dict ) and isinstance( target.get( key ), dict ):
            _merge( target[key], value )
        else:
            target[key] = value


def run_case( case_function, case_name, extra_arguments = None, demo = 'pic_programmer' ):
    """
    The entry point of a case script. Parses the standard arguments, runs case_function( UiSession, arguments ) and
    turns the outcome into ctest's exit codes: 0 passed, 1 failed, 77 skipped.
    """
    parser = argparse.ArgumentParser()
    parser.add_argument( '--build-dir', required = True )
    parser.add_argument( '--source-dir', required = True )
    parser.add_argument( '--output-dir' )

    if extra_arguments:
        extra_arguments( parser )

    arguments = parser.parse_args()
    suffix = ''.join( '-' + str( value ) for key, value in sorted( vars( arguments ).items() )
                      if key not in ( 'build_dir', 'source_dir', 'output_dir' ) and isinstance( value, str ) )
    full_name = case_name + suffix

    def interrupted( signum, frame ):
        raise CaseFailure( 'interrupted by signal %d' % signum )

    # A signal that would end the harness without its cleanup ends the case instead, so the editor and Xvfb are stopped
    # and the scratch directory removed; a SIGKILL is left to die_with_harness
    for signum in ( signal.SIGTERM, signal.SIGHUP, signal.SIGINT ):
        signal.signal( signum, interrupted )

    session = None

    try:
        with UiSession( full_name, arguments.build_dir, arguments.source_dir, arguments.output_dir, demo ) as session:
            case_function( session, arguments )
            check_history_text( session.log_dir )
    except Skip as reason:
        if os.environ.get( 'KICAD_UI_NO_SKIP' ) == '1':
            print( 'FAIL: skipped, and KICAD_UI_NO_SKIP=1 forbids it: %s' % reason )
            return EXIT_FAIL

        print( 'SKIP: %s' % reason )
        return EXIT_SKIP
    except ( CaseFailure, subprocess.TimeoutExpired ) as failure:
        print( 'FAIL: %s' % failure )
        print_picture_failures( session )
        return EXIT_FAIL

    if print_picture_failures( session ):
        return EXIT_FAIL

    print( 'PASS: ' + full_name )
    return EXIT_PASS


def print_picture_failures( session ):
    """Print a summary of the pictures that differed or had no reference, and return how many there were."""
    failures = session.picture_failures if session else []

    if failures:
        print( 'FAIL: %d picture(s) differ or have no reference: %s'
               % ( len( failures ), ', '.join( failure.split( '\n', 1 )[0] for failure in failures ) ) )

    return len( failures )

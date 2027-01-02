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
Local-history saves without blocking the interface (#554), on the largest demo board, with the local history at its
stock five-second cadence.

The PCB editor keeps the board's file text between saves and brings it up to date in slices of a few milliseconds
while it is at rest; a save hands the kept text to a pool thread. The editor traces each slice with its wall time and
the interface thread's processor time, each answer of the board's saver, and the check of an explicit save
(WXTRACE=KICAD_HISTORY_SLICES), on the monotonic clock the pointer moves are stamped with.

Default scenario: a track is nudged (the first edit of the session, so the whole board is formatted, in slices), then
the pointer moves over the canvas, each move five milliseconds after the editor handled the one before (see
move_pointer), across the save, for at least 12 s and until the save has handed over a snapshot and 3 s more. No slice
may take over a frame (16.7 ms) of the interface thread's processor time, the save must have handed over a snapshot and
the history committed it, and no pointer move sent after the edit's own work (its commit and redraw, up to the first
slice) may wait over 100 ms, less the time the editor, the X server and the sender spent waiting for a processor, and
the longest the editor's drawing threads did (SchedulingDelay in the harness; the measure case_online_drc.py has; the
whole-board format these saves replace held the interface for a second). The kept text catches up in the editor's idle
events, which a machine busy with another job gives it more slowly, so the saver may answer not-ready a few times first,
and each answer is reported. The same moves with nothing running come first, for comparison; each phase's waits are
reported, as is the longest slice. The board is then saved with Ctrl+S: the autosave's committed board must equal the
saved file byte for byte, the explicit save's commit must be the saved file, and the explicit save's check of the kept
text must find it equal.

--scenario retry: a track is nudged and its properties opened at once, while the first edit's text is still being
formatted. A dialog stops the slices, so the save, with the cadence at one second, finds the board's text not ready:
it must be asked again a second later, more than once, and commit nothing until the dialog is closed; then the slices
finish and the next ask commits.

--scenario route (routing no longer holds the history back): on a small board of its own, a track is
routed and ended (its commit makes a save owed), and a second route is begun at once and held open across the save,
the pointer moving. The save must take a snapshot while the second route runs, and that snapshot must hold the first
track and not the second: the router keeps what it fixes in its own world until the route ends.

--scenario before (not in ctest): the default scenario's edit and pointer moves only, on any build, reporting the
longest wait of a move around the save. Run against a build without the kept text, it measures the block this work
removes.
"""

import os
import re
import subprocess
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.motion_sampling import Pointer, handled_motions, delays, summary, load_average
from ui_common.routing import start_tool

LARGE_DEMO = 'jetson-agx-thor-baseboard'
TRACE_MASKS = 'KICAD_INPUT_TIMES,KICAD_HISTORY_SLICES'

# The local history at its stock cadence, as git history in the project's folder
DEBOUNCE_SECONDS = 5
COMMON_SETTINGS = { 'system': { 'local_history_debounce': DEBOUNCE_SECONDS },
                    'auto_backup': { 'enabled': True, 'format': 0, 'location': 0 } }

# The retry scenario's cadence: the shortest, so that the retries come within the case's time
RETRY_SETTINGS = { 'system': { 'local_history_debounce': 1 },
                   'auto_backup': { 'enabled': True, 'format': 0, 'location': 0 } }

# The small board the routing scenario routes on (qa/tests/ui/projects)
ROUTE_PROJECT = 'route_keys_two'

# Two tracks in free space on its fitted board, clear of its pads: the first's start and end, and the second's start
FIRST_ROUTE = ( ( 350, 600 ), ( 470, 600 ) )
SECOND_ROUTE_START = ( 350, 650 )

# A track segment on the fitted board, clear of pads and vias (measured), and where the pointer rests
TRACK_POINT = ( 470, 640 )
REST_POINT = ( 700, 990 )

# How long the idle comparison's moves run, and how long after a save's start its moves count as around the save
IDLE_SECONDS = 4
SAVE_SPAN_NS = 500 * 1000 * 1000

# How long the moves go on after the save has handed over a snapshot: the history's commit of it runs on a pool thread
AFTER_SAVE_NS = 3000 * 1000 * 1000

# How long after the edit the before scenario counts moves as waiting on the edit's own work
EDIT_WINDOW_NS = 1500 * 1000 * 1000

# How often the pointer moves, how long, and the most a move may wait (scaled for a sanitizer build)
MOVE_INTERVAL = 0.005
MOVE_SECONDS = 12.0
MAXIMUM_DELAY_MS = 100.0 * harness.TIME_SCALE

# A frame at 60 Hz, the most a slice may hold the interface thread's processor
FRAME_MICROSECONDS = 16700

# How long a move is waited for before the next is sent anyway (a blocked editor must not hold the case up), the
# moves' grid (MOVE_POINTS squared points, two pixels apart) and the most seconds they go on for a condition
HANDLED_WAIT_SECONDS = 5.0
MOVE_POINTS = 100
MOVE_LIMIT_SECONDS = 120.0

MOTION = re.compile( r'input-motion (\d+) (-?\d+) (-?\d+)' )
SLICE = re.compile( r'history-slice (\d+) wall (\d+) cpu (-?\d+) items (\d+) steps (\d+) dirty (\d+) caught-up (\d)' )
SAVE = re.compile( r'history-save (\d+) (\S+) wall (\d+)' )
CHECK = re.compile( r'history-check (\d+) (\S+)(?: (\S+))?' )


def read_trace( session ):
    with open( session.editor_log, 'r', errors = 'replace' ) as handle:
        return handle.read()


def slices_after( text, start ):
    """
    Every slice from start on: ( time, wall microseconds, processor microseconds, items, steps, dirty, caught up ).
    """
    found = [ tuple( int( value ) for value in match ) for match in SLICE.findall( text ) ]
    return [ entry for entry in found if entry[0] >= start ]


def saves_after( text, start ):
    """Every answer of the board's saver from start on: ( time, answer, wall microseconds )."""
    return [ ( int( at ), how, int( wall ) ) for at, how, wall in SAVE.findall( text ) if int( at ) >= start ]


def history_directory( session ):
    return os.path.join( session.project_directory, '.history' )


def git( session, *arguments ):
    return subprocess.run( [ 'git', '-C', history_directory( session ) ] + list( arguments ), stdout = subprocess.PIPE,
                           stderr = subprocess.PIPE, check = True ).stdout


def commits( session ):
    """The history's commits, newest first, as ( hash, subject )."""
    if not os.path.isdir( history_directory( session ) ):
        return []

    try:
        lines = git( session, 'log', '--format=%H %s' ).decode().splitlines()
    except subprocess.CalledProcessError:
        return []

    return [ tuple( line.split( ' ', 1 ) ) for line in lines if line ]


def board_in_commit( session, commit ):
    return git( session, 'show', '%s:%s' % ( commit, os.path.basename( session.project_path ) ) )


def segment_count( data ):
    """How many track segments a board file holds."""
    return len( re.findall( rb'\(segment\b', data ) )


def open_large_board( session, settings ):
    session.demo = LARGE_DEMO
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = TRACE_MASKS

    # Not start_editor(): its pan back to the measured view is a right-button drag, which this large a board can take
    # for a right click, and the case needs only the board fitted
    session.launch( 'pcb', extra_common = settings, project_file = LARGE_DEMO + '.kicad_pcb' )
    session.close_infobar( 'pcb' )
    session.click( *session.position( 'pcb', 'zoom_fit' ) )

    # The heads-up display off: it follows the pointer, and each move then redraws the canvas's overlay, which in
    # software OpenGL costs more than the move itself
    session.key( 'shift+h' )
    session.wait_editor_quiet( timeout = 120 )


def move_track( session, is_opening_properties = False ):
    """
    Select the track at TRACK_POINT and nudge it right a grid step (Ctrl+Right in the house's key profile); with
    is_opening_properties, double-click it at once, which opens its properties (the profile gives them no key). Return
    when the nudge was sent (monotonic nanoseconds). The keys go to the display directly: the harness's key and click
    wait for the editor to go quiet, which the history's slices after the edit would hold up.
    """
    session.click( *TRACK_POINT )
    session.wait_input_handled()
    command = [ 'xdotool', 'key', '--clearmodifiers', 'ctrl+Right' ]

    if is_opening_properties:
        command += [ 'click', '--repeat', '2', '--delay', '80', '1' ]

    sent = time.monotonic_ns()
    session._run( command )
    return sent


def move_pointer( session, seconds, is_done = None ):
    """
    Move the pointer over the canvas for seconds and, when is_done is given, on until it returns true (for at most
    MOVE_LIMIT_SECONDS); return the moves ( sent, x, y ). A move is sent MOVE_INTERVAL after the one before was handled.
    The editor does its idle work (the kept text's slices) only when no input waits, and on a machine that is busy
    with another job a move costs it more than MOVE_INTERVAL: moves sent on a clock queue up, no idle event comes, the
    text does not catch up and every wait is the queue's depth, not the editor's answer. On a quiet machine a move is
    handled within milliseconds and these are the moves of a clock of MOVE_INTERVAL.
    """
    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    left = canvas_x + canvas_width // 2 - 100
    top = canvas_y + canvas_height // 2 - 100
    pointer = Pointer( session.display )
    trace = harness.TraceFollower( session.editor_log )
    moves = []
    numbers = {}
    handled = -1
    start = time.monotonic()
    next_check = start

    try:
        while len( moves ) < MOVE_POINTS * MOVE_POINTS:
            now = time.monotonic()

            if now - start >= seconds and ( is_done is None or now >= next_check and is_done() ):
                break

            if now - start >= MOVE_LIMIT_SECONDS * harness.TIME_SCALE:
                break

            if now >= next_check:
                next_check = now + 0.5

            # a different point each time, so every move can be told apart in the trace
            number = len( moves )
            x = left + number % MOVE_POINTS * 2
            y = top + number // MOVE_POINTS * 2
            moves.append( ( pointer.move( x, y ), x, y ) )
            numbers[( x, y )] = number
            give_up = time.monotonic() + HANDLED_WAIT_SECONDS

            while handled < number and time.monotonic() < give_up:
                for line in trace.new_lines():
                    found = MOTION.search( line )

                    if found:
                        handled = max( handled, numbers.get( ( int( found.group( 2 ) ), int( found.group( 3 ) ) ),
                                                             -1 ) )

                time.sleep( 0.001 )

            time.sleep( MOVE_INTERVAL )
    finally:
        pointer.close()

    return moves


def report_slices( slices ):
    if not slices:
        return 'no slices'

    walls = sorted( entry[1] for entry in slices )
    processors = sorted( entry[2] for entry in slices )
    return '%d slices, %d items; longest %.2f ms wall, %.2f ms processor; all %.0f ms wall' % (
            len( slices ), sum( entry[3] for entry in slices ), walls[-1] / 1000.0, processors[-1] / 1000.0,
            sum( walls ) / 1000.0 )


def phases( moves, waits, slices, saves, values = None ):
    """
    The moves' waits by what the editor was doing when each was sent: the edit's own work (its commit, redraw and
    connectivity, which the history does not touch: up to the first slice, which the first idle event after it runs),
    formatting the kept text in slices, saving (the save to SAVE_SPAN after it), or none of these. Each is the list of
    known values, which are the waits unless values (a list beside them) says otherwise.
    """
    values = waits if values is None else values
    first_slice = slices[0][0] if slices else 0
    slices_span = ( first_slice, slices[-1][0] + slices[-1][1] * 1000 ) if slices else ( 0, 0 )
    save_spans = [ ( at, at + SAVE_SPAN_NS ) for at, _, _ in saves ]
    edit, during_slices, around_save, other = [], [], [], []

    for ( sent, _, _ ), wait, value in zip( moves, waits, values ):
        if wait is None:
            continue

        handled = sent + wait * 1e6

        if sent < first_slice:
            edit.append( value )
        elif any( start <= handled and sent <= end for start, end in save_spans ):
            around_save.append( value )
        elif slices_span[0] <= handled and sent <= slices_span[1]:
            during_slices.append( value )
        else:
            other.append( value )

    return edit, during_slices, around_save, other


def excess_waits( moves, waits, watch, states = None ):
    """
    Each move's wait less what the interface thread, the X server and the sender of the moves spent waiting for a
    processor while it waited and, with states, less what the interface thread waited for its pages to be read from the
    disk (#998), but never less than the time that thread ran (None stays None): the wait that is left is the editor's
    own, work or blocking.
    """
    excess = []

    for ( sent, _, _ ), wait in zip( moves, waits ):
        if wait is None:
            excess.append( None )
            continue

        handled = sent + wait * 1e6
        left = watch.unexplained( sent, handled )

        if states:
            left = max( left - states.page_wait_between( sent, handled ), watch.run_between( sent, handled ) )

        excess.append( left / 1e6 )

    return excess


def worst_moves( moves, waits, origin, count = 5 ):
    """The count longest waits, as 'wait at time' with the time the move was sent, in ms from origin."""
    known = sorted( ( ( wait, sent ) for ( sent, _, _ ), wait in zip( moves, waits ) if wait is not None ),
                    reverse = True )[:count]
    return ', '.join( '%.0f at %+.0f' % ( wait, ( sent - origin ) / 1e6 ) for wait, sent in known )


def default_case( session ):
    open_large_board( session, COMMON_SETTINGS )

    with harness.SchedulingDelay( [ session.editor.pid, session.xvfb.pid, os.getpid() ],
                                  worker_pids = [ session.editor.pid ] ) as watch:
        # The same moves with nothing running, for comparison: the editor's own cost of a move on this machine now
        idle = move_pointer( session, IDLE_SECONDS )
        session.wait_editor_quiet()
        idle_waits = delays( idle, handled_motions( read_trace( session ) ) )
        print( 'idle, load %s: %s' % ( load_average(), summary( idle_waits ) ) )
        print( 'idle, less the scheduling delay: %s' % summary( excess_waits( idle, idle_waits, watch ) ) )

        edited = move_track( session )
        session.wait_title( r'^\*', 30 )

        def is_saved():
            snapshots = [ at for at, how, _ in saves_after( read_trace( session ), edited ) if how == 'snapshot' ]
            return bool( snapshots ) and time.monotonic_ns() >= snapshots[0] + AFTER_SAVE_NS

        # What the editor's threads were doing, for the slowest move (#998)
        with harness.ThreadStates( session.editor.pid ) as states:
            moves = move_pointer( session, MOVE_SECONDS, is_saved )

        session.move( *REST_POINT )
        session.wait_editor_quiet( timeout = 120 )

        text = read_trace( session )
        slices = slices_after( text, edited )
        saves = saves_after( text, edited )
        waits = delays( moves, handled_motions( text ) )
        excess = excess_waits( moves, waits, watch, states )

    print( 'load %s' % load_average() )
    print( 'the first edit of the session: %s' % report_slices( slices ) )
    print( 'the saver: %s' % ', '.join( '%s %.2f ms' % ( how, wall / 1000.0 ) for _, how, wall in saves ) )
    print( 'slices ran %.2f s to %.2f s after the edit; the first move after it was handled %.2f s after it'
           % ( ( slices[0][0] - edited ) / 1e9, ( slices[-1][0] - edited ) / 1e9,
               ( moves[0][0] + waits[0] * 1e6 - edited ) / 1e9 ) )
    print( 'pointer moves from the edit on: %s' % summary( waits ) )
    print( 'less the time the editor, the X server and the sender spent waiting for a processor, and the editor for '
           'its pages from the disk: %s' % summary( excess ) )
    edit, during_slices, around_save, other = phases( moves, waits, slices, saves, excess )
    print( 'by phase, so reduced: the edit\'s own work %s; slices %s; save %s; the rest %s'
           % ( summary( edit ), summary( during_slices ), summary( around_save ), summary( other ) ) )
    print( 'longest waits, so reduced (ms, at ms from the save): %s'
           % worst_moves( moves, excess, saves[0][0] if saves else edited ) )

    # The slowest move after the edit's own work, so reduced, and what the threads did while it waited
    first_slice = slices[0][0] if slices else edited
    history_moves = [ ( wait, move ) for move, wait, raw in zip( moves, excess, waits )
                      if wait is not None and raw is not None and move[0] >= first_slice ]
    slowest_threads = 'no move'

    if history_moves:
        slowest_wait, slowest_move = max( history_moves, key = lambda entry: entry[0] )
        raw = waits[moves.index( slowest_move )]
        slowest_threads = 'the slowest move, %.1f ms so reduced, %.1f ms as waited: %s' % (
                slowest_wait, raw, states.report( slowest_move[0], slowest_move[0] + raw * 1e6 ) )

    # The items the slices waited on, which the editor names when it traces the slices (history-slow-item)
    slow_items = re.findall( r'history-slow-item [^\n]*', text )
    slowest_threads += '; slow items: %s' % ( '; '.join( slow_items ) if slow_items else 'none' )
    print( slowest_threads )

    session.check( slices and slices[-1][6] == 1, 'the kept text did not catch up: %s' % report_slices( slices ) )
    session.check( all( entry[2] >= 0 for entry in slices ), 'a slice has no processor time' )
    longest = max( entry[2] for entry in slices )
    session.check( longest <= FRAME_MICROSECONDS,
                   'a slice held the interface thread for %.2f ms of processor time (at most %.1f)'
                   % ( longest / 1000.0, FRAME_MICROSECONDS / 1000.0 ) )
    session.check( any( how == 'snapshot' for _, how, _ in saves ),
                   'the save handed over no snapshot: %s' % [ how for _, how, _ in saves ] )

    # The commit is made on a pool thread, after the save has handed the snapshot over
    def autosave_commits():
        return [ commit for commit, subject in commits( session ) if subject.startswith( 'Autosave' ) ]

    harness.wait_for( autosave_commits, 60, 'the history to commit the autosave' )
    autosaves = autosave_commits()

    known = [ wait for wait in waits if wait is not None ]
    session.check( len( known ) >= len( moves ) // 2, 'only %d of %d moves were handled' % ( len( known ),
                                                                                           len( moves ) ) )
    history_waits = during_slices + around_save + other
    session.check( history_waits and max( history_waits ) <= MAXIMUM_DELAY_MS,
                   'a move after the edit\'s own work waited %.1f ms, less the time the editor, the X server and the '
                   'sender spent waiting for a processor, the longest its drawing threads did, and what the editor '
                   'waited for its pages from the disk (at most %.0f): %s; %s'
                   % ( max( history_waits or [ -1 ] ), MAXIMUM_DELAY_MS, summary( history_waits ), slowest_threads ) )
    session.check( around_save, 'no move was sent around the save' )

    # The explicit save: the history takes the saved file, and the kept text is checked against it
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 60 )
    harness.wait_for( lambda: CHECK.search( read_trace( session ), 0 ) and any(
            how in ( 'equal', 'differs', 'skipped', 'unreadable' )
            for at, how, _ in CHECK.findall( read_trace( session ) ) ), 60, 'the check of the saved file' )

    with open( session.project_path, 'rb' ) as handle:
        saved = handle.read()

    history = commits( session )
    session.check( history and history[0][1].startswith( 'PCB Save' ), 'the explicit save made no commit: %s'
                   % history[:3] )
    session.check( board_in_commit( session, history[0][0] ) == saved,
                   'the explicit save committed a board that is not the saved file' )

    autosaved = board_in_commit( session, autosaves[0] )
    session.check( autosaved == saved, 'the autosave committed a board that differs from the saved file (%d bytes '
                   'against %d)' % ( len( autosaved ), len( saved ) ) )

    checks = [ ( how, detail ) for at, how, detail in CHECK.findall( read_trace( session ) ) if how != 'started' ]
    print( 'the check of the explicit save: %s' % checks )
    session.check( checks and checks[-1][0] == 'equal', 'the kept text was not found equal to the saved file: %s'
                   % checks )


def retry_case( session ):
    open_large_board( session, RETRY_SETTINGS )

    # The edit, then its properties at once: the dialog comes up while the first edit's text is being formatted
    edited = move_track( session, is_opening_properties = True )
    dialog = session.wait_for_window( r'Track & Via Properties', 60 )

    # The cadence is a second: wait out the first save and two retries
    time.sleep( 4.0 )
    text = read_trace( session )
    asked = saves_after( text, edited )
    not_ready = [ at for at, how, _ in asked if how == 'not-ready' ]
    print( 'with the dialog up: %s' % ', '.join( '%s at %.2f s' % ( how, ( at - edited ) / 1e9 )
                                               for at, how, _ in asked ) )

    # The dialog may come up before the first idle event, and then no slice has run at all
    slices = slices_after( text, edited )
    print( 'slices before the dialog: %s' % report_slices( slices ) )
    session.check( not ( slices and slices[-1][6] ),
                   'the first edit\'s text caught up before the dialog came up; nothing was left to be not ready' )
    session.check( len( not_ready ) >= 2, 'the save was not asked again after not ready: %s' % asked )
    gaps = [ ( later - earlier ) / 1e9 for earlier, later in zip( not_ready, not_ready[1:] ) ]
    session.check( all( 0.9 <= gap <= 1.0 + 1.0 * harness.TIME_SCALE for gap in gaps ),
                   'the retries were not a second apart: %s' % gaps )
    session.check( not any( subject.startswith( 'Autosave' ) for _, subject in commits( session ) ),
                   'an autosave was committed while the board was not ready' )

    # Closed, the slices finish and the next ask commits
    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: not session.find_window( r'Track & Via Properties' ), 30, 'the properties to close' )
    harness.wait_for( lambda: any( subject.startswith( 'Autosave' ) for _, subject in commits( session ) ), 60,
                      'the autosave commit after the dialog closed' )
    asked = saves_after( read_trace( session ), edited )
    print( 'after the dialog: %s'
           % ', '.join( '%s at %.2f s' % ( how, ( at - edited ) / 1e9 ) for at, how, _ in asked ) )
    session.check( asked[-1][1] == 'snapshot', 'the commit was not of a snapshot: %s' % asked[-1:] )


def route_case( session ):
    session.demo = ROUTE_PROJECT
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = TRACE_MASKS
    session.start_editor( 'pcb', project_file = ROUTE_PROJECT + '.kicad_pcb', extra_common = COMMON_SETTINGS )

    with open( session.project_path, 'rb' ) as handle:
        original = segment_count( handle.read() )

    # The first track, in free space, finished with a double-click (End is Redraw in the house's key profile): it is
    # committed, and a save is owed from then on
    session.move( *FIRST_ROUTE[0] )
    session.wait_idle()
    start_tool( session, ( 'p', 't' ) )
    session.click( *FIRST_ROUTE[0] )
    session.carry( *FIRST_ROUTE )
    session.double_click( *FIRST_ROUTE[1] )
    session.wait_title( r'^\*', 30 )

    # The second, begun at once and held open across the save
    session.click( *SECOND_ROUTE_START )
    routing = time.monotonic_ns()
    deadline = time.monotonic() + DEBOUNCE_SECONDS + 4.0
    step = 0

    while time.monotonic() < deadline:
        step += 1
        session.move( SECOND_ROUTE_START[0] + 100 + step % 2 * 20, SECOND_ROUTE_START[1] )
        time.sleep( 0.1 )

    routed = time.monotonic_ns()
    during = [ ( at, how ) for at, how, _ in saves_after( read_trace( session ), routing ) if at < routed ]
    autosaves = [ commit for commit, subject in commits( session ) if subject.startswith( 'Autosave' ) ]
    print( 'the saver while the second route ran: %s' % during )

    session.check( any( how == 'snapshot' for _, how in during ), 'no snapshot was taken while routing: %s' % during )
    session.check( autosaves, 'the history has no autosave commit' )
    committed = segment_count( board_in_commit( session, autosaves[0] ) )

    # Finished, the second track is committed too, and the saved board has it
    session.double_click( *session.pointer() )
    session.wait_input_handled()
    session.key( 'Escape' )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 60 )

    with open( session.project_path, 'rb' ) as handle:
        saved = segment_count( handle.read() )

    print( 'segments: %d at the start, %d in the snapshot taken while routing, %d saved after the second route'
           % ( original, committed, saved ) )
    session.check( committed > original, 'the snapshot taken while routing lacks the first track' )
    session.check( saved > committed, 'the snapshot taken while routing holds the second track, or it was not routed' )


def longest_gap( text, start ):
    """The longest time between two pointer moves the editor handled, from start on, in ms: its longest block."""
    handled = [ at for at, _, _ in handled_motions( text ) if at >= start ]
    gaps = [ ( later - earlier ) / 1e6 for earlier, later in zip( handled, handled[1:] ) ]
    return max( gaps ) if gaps else -1


def before_case( session ):
    """
    The same measure on any build, with or without the kept text: the edit, then pointer moves every MOVE_INTERVAL
    across the save. Moves sent in the first EDIT_WINDOW_NS after the edit wait on the edit's own work, which this work
    does not touch, and are reported apart; the rest hold the save.
    """
    open_large_board( session, COMMON_SETTINGS )

    idle = move_pointer( session, IDLE_SECONDS )
    session.wait_editor_quiet()
    idle_waits = delays( idle, handled_motions( read_trace( session ) ) )

    edited = move_track( session )
    session.wait_title( r'^\*', 30 )
    moves = move_pointer( session, MOVE_SECONDS )
    session.move( *REST_POINT )
    session.wait_editor_quiet( timeout = 120 )

    text = read_trace( session )
    waits = delays( moves, handled_motions( text ) )
    known = [ ( sent, wait ) for ( sent, _, _ ), wait in zip( moves, waits ) if wait is not None ]
    edit = [ wait for sent, wait in known if sent < edited + EDIT_WINDOW_NS ]
    rest = [ wait for sent, wait in known if sent >= edited + EDIT_WINDOW_NS ]
    saves = saves_after( text, edited )

    print( 'load %s; idle: %s' % ( load_average(), summary( idle_waits ) ) )
    print( 'the edit\'s first %.1f s: %s' % ( EDIT_WINDOW_NS / 1e9, summary( edit ) ) )
    print( 'after it, across the save: %s; longest block between handled moves %.1f ms'
           % ( summary( rest ), longest_gap( text, edited + EDIT_WINDOW_NS ) ) )
    print( 'the saver: %s' % ( ', '.join( '%s %.2f ms' % ( how, wall / 1000.0 ) for _, how, wall in saves )
                               or 'no trace (a build without the kept text)' ) )
    print( 'timing-result idle-worst %.1f edit-worst %.1f rest-worst %.1f rest-gap %.1f'
           % ( max( wait for wait in idle_waits if wait is not None ), max( edit or [ -1 ] ), max( rest or [ -1 ] ),
               longest_gap( text, edited + EDIT_WINDOW_NS ) ) )


def case( session, arguments ):
    # Every scenario times the interface thread's slices and waits, and the suite's check of the history text after
    # every edit (#897) formats the whole board there, so it is off here; this case checks the text against the saved
    # file itself
    session.is_history_text_checked = False

    if arguments.scenario == 'retry':
        retry_case( session )
    elif arguments.scenario == 'route':
        route_case( session )
    elif arguments.scenario == 'before':
        before_case( session )
    else:
        default_case( session )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = [ 'retry', 'route', 'before' ] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'history_save', add_arguments ) )

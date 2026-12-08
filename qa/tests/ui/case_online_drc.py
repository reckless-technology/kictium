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
On-line DRC (design 5.2): with the switch in Preferences on, a footprint moved onto a neighbor gets its violation marker
and the DRC color on the board a moment after the move is placed, with no T D; moved back, the marker goes. The switch
and its place are the setting editing.online_drc, which the case writes in the editor's settings file.

The editor then has to stay up (issue 386: it aborted a few seconds after the move back). The autosave runs at its
stock five-second cadence here rather than the suite's none, because the editor's timers are what an on-line run used
to dispatch from inside the checker while its worker threads were reading the board; the case waits out a cycle.

The overlay is read as pixels: nothing on the canvas is the overlay's green until a violation is drawn. The markers
are drawn in the same green, so no green is no marker either.

--scenario whole_board (the on-line worker, #340): on the largest demo board, a board minimum changed in the rules
editor and OK start a check of the whole board on the worker's thread. During that run the case moves the pointer over
the canvas every 100 ms and measures how long each move waits before the editor handles it, from the box showing to the
run's result being taken: none may wait over 100 ms. Putting the result on the board is the interface's own work and is
reported apart. The moves are ten a second rather than a hand's sixty: under software OpenGL each move's redraw costs
tens of milliseconds, and faster moves measure the renderer, not the check. The heads-up display is off for the same
reason. A second change starts a run that is cancelled with a click on the box's Cancel, and the status bar then says
the check is incomplete (captured). A third, with fewer violations than a run reports of one kind, is let finish, and
the on-line markers then equal the on-line kinds' markers of a batch run (C C). The times are read from the editor's
trace (KICAD_INPUT_TIMES and KICAD_ONLINE_DRC), on the same monotonic clock as the moves, which are sent through XTest.

--scenario drop_undo (#475): with on-line DRC on, a part is dropped onto a neighbor and Ctrl+Z pressed at once, while
the check of the drop runs. The board must look as it did before the drop within a second of the key; Ctrl+Y then
shows the drop again, so the undo did undo it.
"""

import ctypes
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_rules_editor import Editor, DIALOG_TITLE, OK
from case_rules_settings import open_page, MINIMUM_CLEARANCE, KEY_NAMES

EDITOR_SETTINGS = { 'editing': { 'online_drc': True }, 'DRC': { 'refill_zones': False } }
# The autosave at its stock cadence (seconds), into the project's local history
COMMON_SETTINGS = { 'system': { 'local_history_debounce': 5 }, 'auto_backup': { 'enabled': True } }
AUTOSAVE_SECONDS = 5

# the board, below the heads-up display
BOARD_REGION = ( 36, 215, 982, 690 )
# R10, and a point to carry it to that is on top of another part
R10_POINT = ( 325, 262 )
ONTO_POINT = ( 380, 330 )
# where the pointer rests while the board is captured: on the status bar, clear of the canvas
REST_POINT = ( 700, 990 )

# The whole-board scenario's board, and the traces the editor writes for it
LARGE_DEMO = 'jetson-agx-thor-baseboard'
TRACE_MASKS = 'KICAD_INPUT_TIMES,KICAD_ONLINE_DRC'

# The board minimum clearances typed for the measured run, the cancelled one and the one compared with a batch run (the
# demo's own is 0.1 mm, at which it has no violation of an on-line kind; 0.105 mm finds thousands, 0.1002 mm two)
MEASURED_CLEARANCE = '0.105'
CANCELLED_CLEARANCE = '0.11'
COMPARED_CLEARANCE = '0.1002'

# How often the pointer is moved, how long it is moved with nothing running, and the most a move may wait in a run
# (KICAD_UI_TIME_SCALE scales it with the rest, for a sanitizer build)
MOVE_INTERVAL = 0.1
IDLE_SECONDS = 5.0
MAXIMUM_DELAY_MS = 100.0 * harness.TIME_SCALE

# The box's geometry, as pcb_drc_run_box.cpp lays it out on the canvas (screen pixels): the panel is centered across
# the top, MINIMUM_CHARACTERS wide while no line is longer, and Cancel is at the right of its last row
GLYPH_HEIGHT = 9.5
CHARACTER_ADVANCE = 0.82
MINIMUM_CHARACTERS = 56
PANEL_PADDING = 8.0
CANVAS_MARGIN = 8.0
LINE_HEIGHT = GLYPH_HEIGHT * 1.4
ROW_HEIGHT = LINE_HEIGHT + 3.0
CANCEL_CHARACTERS = 8.0
BOX_LINES = 3

# The left of the status bar, where the editor's messages are: from the window's left, its height from the bottom
STATUS_WIDTH = 320
STATUS_HEIGHT = 24

# The undo of #475: how soon the board must look as it did
UNDO_SECONDS = 1.0
# The heads-up display at the top left of BOARD_REGION, which names what was last under the pointer
HUD_IN_BOARD = ( 0, 0, 380, 24 )

PUBLISHED = r'online-publish \d+ generation \d+ run (\d) incomplete (\d) error (\d) whole (\d)'


def count_drc_green( session, region ):
    """How many pixels of the region are the DRC color (#00FF00 in the classic theme, which the harness starts with)."""
    picture = session.grab( region )
    text = subprocess.run( [ 'convert', 'png:-', 'txt:-' ], input = picture, stdout = subprocess.PIPE, check = True ).stdout

    return text.count( b'#00FF00' )


def move_part( session, start, end ):
    session.key( 'm', 'c' )
    session.click( *start )
    session.carry( start, end )
    session.click( *end )
    session.move( 800, 500 )


class Pointer:
    """
    Pointer moves sent straight to the X server (XTest), each stamped with the monotonic clock the editor's trace uses,
    with no program started per move.
    """

    def __init__( self, display ):
        try:
            self.x11 = ctypes.CDLL( 'libX11.so.6' )
            self.xtst = ctypes.CDLL( 'libXtst.so.6' )
        except OSError as error:
            raise harness.Skip( 'libX11 or libXtst cannot be loaded: %s' % error )

        self.x11.XOpenDisplay.restype = ctypes.c_void_p
        self.x11.XOpenDisplay.argtypes = [ ctypes.c_char_p ]
        self.x11.XFlush.argtypes = [ ctypes.c_void_p ]
        self.x11.XCloseDisplay.argtypes = [ ctypes.c_void_p ]
        self.xtst.XTestFakeMotionEvent.argtypes = [ ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                                    ctypes.c_ulong ]

        self.connection = self.x11.XOpenDisplay( display.encode() )

        if not self.connection:
            raise harness.CaseFailure( 'cannot open the display %s' % display )

    def move( self, x, y ):
        """Move the pointer and return when the move was sent, in monotonic nanoseconds."""
        sent = time.monotonic_ns()
        self.xtst.XTestFakeMotionEvent( self.connection, -1, x, y, 0 )
        self.x11.XFlush( self.connection )
        return sent

    def close( self ):
        self.x11.XCloseDisplay( self.connection )


def read_trace( session ):
    with open( session.editor_log, 'r', errors = 'replace' ) as handle:
        return handle.read()


def box_times( text, event ):
    """The times (monotonic nanoseconds) of the trace's online-box lines of an event: 'shown' or 'hidden'."""
    return [ int( found ) for found in re.findall( r'online-box %s (\d+)' % event, text ) ]


def handled_motions( text ):
    """Every motion the editor handled, as ( time, x, y ) in the order it handled them."""
    return [ ( int( t ), int( x ), int( y ) ) for t, x, y in re.findall( r'input-motion (\d+) (-?\d+) (-?\d+)', text ) ]


def delays( moves, handled ):
    """
    How long each move waited, in milliseconds: from when it was sent to when the editor handled it or, since the
    toolkit folds moves that queue up into the last, a later one. None for a move the editor never got to.
    """
    index = { ( x, y ): number for number, ( _, x, y ) in enumerate( moves ) }
    waits = []

    for number, ( sent, _, _ ) in enumerate( moves ):
        wait = None

        for at, x, y in handled:
            if at >= sent and index.get( ( x, y ), -1 ) >= number:
                wait = ( at - sent ) / 1e6
                break

        waits.append( wait )

    return waits


def marker_lines( text, what ):
    """The on-line markers on the board as the last '<what>-markers' block of the trace lists them, one line each."""
    start = text.rfind( '%s-markers ' % what )

    if start < 0:
        return None

    count = int( re.match( r'%s-markers \d+ count (\d+)' % what, text[start:] ).group( 1 ) )
    return re.findall( r'%s-marker (.*)' % what, text[start:] )[:count]


def cancel_point( session ):
    """Where the box's Cancel is on the screen."""
    canvas_x, canvas_y, canvas_width, _ = session.canvas_rectangle()
    width = MINIMUM_CHARACTERS * CHARACTER_ADVANCE * GLYPH_HEIGHT + PANEL_PADDING * 2
    left = max( CANVAS_MARGIN, ( canvas_width - width ) / 2 )
    cancel_width = CANCEL_CHARACTERS * CHARACTER_ADVANCE * GLYPH_HEIGHT
    cancel_left = left + width - PANEL_PADDING - cancel_width
    row_top = CANVAS_MARGIN + PANEL_PADDING + BOX_LINES * ROW_HEIGHT
    return int( canvas_x + cancel_left + cancel_width / 2 ), int( canvas_y + row_top + LINE_HEIGHT / 2 )


def change_minimum_clearance( session, value ):
    """
    Type a board minimum clearance in the rules editor and press OK, without waiting for the editor afterwards: the
    on-line check of the whole board that OK starts is what the caller watches.
    """
    session.key( 'd', 'r' )
    editor = Editor( session )
    open_page( editor, 'Board Minimums' )
    editor.click( *MINIMUM_CLEARANCE )
    editor.press( 'ctrl+a' )
    session.key( *[ KEY_NAMES.get( c, c ) for c in value ], window = editor.window, refocus = False )
    editor.press( 'Tab' )

    session.move( *editor.point( *OK ) )
    session.wait_editor_quiet()
    session._run( [ 'xdotool', 'click', '1' ] )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 30, 'the rules editor to close' )


def wait_for_box( session, event, count_before, timeout = 120 ):
    """Wait until the trace has one more online-box line of the event than it had; return its time."""
    def is_there():
        times = box_times( read_trace( session ), event )
        return len( times ) > count_before and times[-1]

    return harness.wait_for( is_there, timeout, 'the on-line check\'s box to be %s' % event, interval = 0.02 )


def move_about( pointer, area, until ):
    """Move the pointer about the area every MOVE_INTERVAL until until() is true; return the moves ( sent, x, y )."""
    left, top = area
    moves = []

    while not until():
        # a different point each time, so every move can be told apart in the trace
        number = len( moves )

        if number >= 50 * 50:
            raise harness.CaseFailure( 'the on-line check did not end while the pointer moved' )

        x = left + number % 50 * 4
        y = top + number // 50 * 4
        moves.append( ( pointer.move( x, y ), x, y ) )
        time.sleep( MOVE_INTERVAL )

    return moves


def summary( waits ):
    known = sorted( wait for wait in waits if wait is not None )

    if not known:
        return 'no moves'

    def percentile( fraction ):
        return known[ min( len( known ) - 1, int( fraction * len( known ) ) ) ]

    return 'n=%d median %.1f ms, 95th %.1f ms, worst %.1f ms' % ( len( known ), percentile( 0.5 ), percentile( 0.95 ),
                                                                 known[-1] )


def load_average():
    with open( '/proc/loadavg', 'r' ) as handle:
        return ' '.join( handle.read().split()[:3] )


def whole_board_case( session ):
    session.demo = LARGE_DEMO
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = TRACE_MASKS

    # Not start_editor(): its pan back to the measured view is a right-button drag, which this large a board can take
    # for a right click, and the case needs only the board fitted
    session.launch( 'pcb', extra_editor = EDITOR_SETTINGS, project_file = LARGE_DEMO + '.kicad_pcb' )
    session.close_infobar( 'pcb' )
    session.click( *session.position( 'pcb', 'zoom_fit' ) )

    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    center = ( canvas_x + canvas_width // 2, canvas_y + canvas_height // 2 )

    # The heads-up display off: it follows the pointer, and each move then redraws the canvas's overlay (the board's
    # ratsnest with it), which in software OpenGL costs more than the move itself
    session.key( 'shift+h' )

    # The worker copies the board once the editor has it, and builds the copy on its own thread
    session.wait_editor_quiet( timeout = 120 )

    area = ( center[0] - 100, center[1] - 100 )
    pointer = Pointer( session.display )

    try:
        # The same moves with nothing running, for comparison
        idle_start = time.monotonic()
        idle = move_about( pointer, area, lambda: time.monotonic() - idle_start >= IDLE_SECONDS )
        session.wait_editor_quiet()
        idle_waits = delays( idle, handled_motions( read_trace( session ) ) )
        print( 'idle, load %s: %s' % ( load_average(), summary( idle_waits ) ) )

        # A run of the whole board, measured: the pointer moves over the canvas the whole time it runs
        shown = len( box_times( read_trace( session ), 'shown' ) )
        hidden = len( box_times( read_trace( session ), 'hidden' ) )
        change_minimum_clearance( session, MEASURED_CLEARANCE )
        moves = move_about( pointer, area, lambda: len( box_times( read_trace( session ), 'hidden' ) ) > hidden )
    finally:
        pointer.close()

    session.wait_editor_quiet()
    text = read_trace( session )
    shown_times = box_times( text, 'shown' )
    session.check( len( shown_times ) > shown, 'the run ended before the box was shown' )
    run_start = shown_times[shown]
    def first_after( pattern ):
        return [ int( found ) for found in re.findall( pattern, text ) if int( found ) > run_start ][0]

    result_taken = first_after( r'online-result (\d+)' )
    published_at = first_after( r'online-publish (\d+)' )
    waits = delays( moves, handled_motions( text ) )

    # The run is from the box showing to its result being taken; putting the result on the board (the publish) is the
    # interface's own work and is measured on its own. A move sent during the run but handled only after the publish
    # waited on the run until the publish began.
    during = []

    for ( sent, _, _ ), wait in zip( moves, waits ):
        if run_start <= sent < result_taken:
            handled = sent + wait * 1e6 if wait is not None else None
            during.append( ( min( handled, result_taken ) - sent ) / 1e6 if handled is not None else
                           ( result_taken - sent ) / 1e6 )

    print( 'run (box shown to result taken) %.0f ms; moves during the run, load %s: %s'
           % ( ( result_taken - run_start ) / 1e6, load_average(), summary( during ) ) )
    print( 'publishing the result took %.0f ms; every move from OK on, publish included: %s'
           % ( ( published_at - result_taken ) / 1e6, summary( waits ) ) )

    published = re.findall( PUBLISHED, text )
    session.check( published and published[-1] == ( '1', '0', '0', '1' ),
                   'the measured run was not published as a finished check of the whole board: %s' % published[-1:] )
    session.check( len( during ) >= 10, 'only %d moves fell inside the run' % len( during ) )
    session.check( max( during ) <= MAXIMUM_DELAY_MS,
                   'a move waited %.1f ms during the run (at most %.0f): %s' % ( max( during ), MAXIMUM_DELAY_MS,
                                                                                 summary( during ) ) )

    # Another run of the whole board, cancelled with a click on the box's Cancel
    session.wait_editor_quiet()
    shown = len( box_times( read_trace( session ), 'shown' ) )
    hidden = len( box_times( read_trace( session ), 'hidden' ) )
    change_minimum_clearance( session, CANCELLED_CLEARANCE )
    wait_for_box( session, 'shown', shown )
    session._run( [ 'xdotool', 'mousemove', '--sync' ] + [ str( value ) for value in cancel_point( session ) ] )
    session._run( [ 'xdotool', 'click', '1' ] )
    wait_for_box( session, 'hidden', hidden )

    published = re.findall( PUBLISHED, read_trace( session ) )
    session.check( published and published[-1] == ( '1', '1', '0', '1' ),
                   'the cancelled run was not published as an incomplete check of the whole board: %s'
                   % ( published[-1:] or 'nothing published' ) )

    session.move( *REST_POINT )
    session.wait_editor_quiet()
    _, window_height = session.window_size( session.window_id )
    session.check_picture( 'status_canceled', ( 0, window_height - STATUS_HEIGHT, STATUS_WIDTH, STATUS_HEIGHT ),
                           fuzz = 4.0, threshold = 30 )

    # A last run, let finish, whose violations are fewer than a run reports of one kind (500): which of more than that
    # a run reports depends on the order its threads find them in, on-line or batch
    published_before = len( re.findall( PUBLISHED, read_trace( session ) ) )
    change_minimum_clearance( session, COMPARED_CLEARANCE )
    harness.wait_for( lambda: len( re.findall( PUBLISHED, read_trace( session ) ) ) > published_before, 120,
                      'the last run to be published' )
    session.wait_editor_quiet()
    text = read_trace( session )
    published = re.findall( PUBLISHED, text )
    session.check( published[-1] == ( '1', '0', '0', '1' ),
                   'the last run was not published as a finished check of the whole board: %s' % published[-1:] )

    # Settled, the on-line markers are what a batch run finds of the on-line kinds
    online = marker_lines( text, 'online' )
    session.move( *REST_POINT )
    session.key( 'c', 'c' )
    batch = harness.wait_for( lambda: marker_lines( read_trace( session ), 'batch' ), 300, 'the batch run' )

    print( 'on-line markers %d, batch markers of the on-line kinds %d' % ( len( online ), len( batch ) ) )
    session.check( len( online ) > 0, 'the last run found no violation to compare' )
    session.check( online == batch, 'the on-line markers differ from the batch run: %d on-line, %d batch, first '
                   'difference %s' % ( len( online ), len( batch ),
                                       next( ( pair for pair in zip( online, batch ) if pair[0] != pair[1] ), None ) ) )


def drop_undo_case( session ):
    session.env['KICAD_ENABLE_WXTRACE'] = '1'
    session.env['WXTRACE'] = TRACE_MASKS
    session.start_editor( 'pcb', extra_editor = EDITOR_SETTINGS )

    session.move( *REST_POINT )
    session.wait_idle( BOARD_REGION )
    before = os.path.join( session.work_dir, 'before_drop.png' )

    with open( before, 'wb' ) as handle:
        handle.write( session.grab( BOARD_REGION ) )

    # The drop, and Ctrl+Z at once, while the check of the drop is running
    session.key( 'm', 'c' )
    session.click( *R10_POINT )
    session.carry( R10_POINT, ONTO_POINT )
    session._run( [ 'xdotool', 'click', '1' ] )
    session.move( *REST_POINT )
    pressed = time.monotonic()
    session.key( 'ctrl+z' )

    # The undo leaves R10 selected, which draws it highlighted: Esc clears that, as a person would
    session.key( 'Escape' )

    probe = os.path.join( session.work_dir, 'after_undo.png' )
    grabs = []

    def is_restored():
        with open( probe, 'wb' ) as handle:
            handle.write( session.grab( BOARD_REGION ) )

        grabbed = time.monotonic()
        differing = session.compare_files( probe, before, 4.0, 0, [ HUD_IN_BOARD ] )
        grabs.append( ( grabbed - pressed, differing ) )
        return differing <= 400

    try:
        harness.wait_for( is_restored, 30, 'the board to look as it did before the drop', interval = 0.02 )
    except harness.CaseFailure:
        # both pictures stay beside the output, to see what the undo left
        for path, name in ( ( before, 'before_drop' ), ( probe, 'after_undo' ) ):
            kept = os.path.join( session.output_dir, '%s.%s.actual.png' % ( session.case_name, name ) )
            shutil.copyfile( path, kept )
            session.captures.append( kept )

        raise

    # The time the matching capture returned, not the end of its comparison, which costs ~0.2 s on a slow runner
    elapsed = grabs[-1][0]
    print( 'the board looked as before the drop %.2f s after Ctrl+Z, load %s' % ( elapsed, load_average() ) )
    print( '  captures (seconds after the key, pixels differing): %s'
           % ', '.join( '%.2f:%d' % grab for grab in grabs ) )

    # What the on-line check did around the key, on the same clock
    for line in re.findall( r'online-(?:publish|box|submit|worker) .*', read_trace( session ) ):
        stamp = int( re.search( r'(\d{6,})', line ).group( 1 ) ) / 1e9 - pressed

        if stamp > -2.0:
            print( '  %+.3f s %s' % ( stamp, line ) )

    session.check( elapsed <= UNDO_SECONDS, 'the undo took %.2f s to show (at most %.1f)' % ( elapsed, UNDO_SECONDS ) )

    # Still restored once everything has settled, and the drop was real: redo shows it again
    session.wait_idle( BOARD_REGION )
    session.check( is_restored(), 'the board changed again after the undo had shown' )
    session.key( 'ctrl+y' )
    session.wait_idle( BOARD_REGION )
    session.check( not is_restored(), 'Ctrl+Y did not bring the drop back, so the drop never happened' )


def move_case( session ):
    session.start_editor( 'pcb', extra_editor = EDITOR_SETTINGS, extra_common = COMMON_SETTINGS )

    session.move( *REST_POINT )
    session.wait_idle( BOARD_REGION )
    session.check( count_drc_green( session, BOARD_REGION ) == 0, 'the board has the DRC color before any edit' )

    # The move is placed; no Design Rule Checker is run, yet the violation is drawn
    move_part( session, R10_POINT, ONTO_POINT )
    session.move( *REST_POINT )

    harness.wait_for( lambda: count_drc_green( session, BOARD_REGION ) > 0, 20,
                      'the on-line check to draw the violation' )
    session.wait_idle( BOARD_REGION )
    session.check_picture( 'violation', BOARD_REGION, fuzz = 4.0, threshold = 400 )

    # Moved back, the violation is gone
    move_part( session, ONTO_POINT, R10_POINT )
    session.move( *REST_POINT )

    harness.wait_for( lambda: count_drc_green( session, BOARD_REGION ) == 0, 20,
                      'the on-line check to take the violation away' )

    # The editor outlives the run that took the marker away and an autosave after it, and nothing comes back
    deadline = time.monotonic() + AUTOSAVE_SECONDS + 1.5

    while time.monotonic() < deadline:
        session.check( session.editor.poll() is None,
                       'the editor exited (%s) after the move back' % session.editor.poll() )
        time.sleep( 0.25 )

    session.wait_idle( BOARD_REGION )
    session.check( count_drc_green( session, BOARD_REGION ) == 0, 'the violation came back after the move back' )


def case( session, arguments ):
    if arguments.scenario == 'whole_board':
        whole_board_case( session )
    elif arguments.scenario == 'drop_undo':
        drop_undo_case( session )
    else:
        move_case( session )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = [ 'whole_board', 'drop_undo' ] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'online_drc', add_arguments ) )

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
ThreadStates.page_wait_between() and the history case's excess_waits() on made-up samples: a wait for a page read from
the disk is taken off a move's wait, and nothing else is (#998). The first samples are those of the move that failed in
CI: nine in a row with the interface thread asleep outside any system call, one major fault.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_history_save import excess_waits

PID = 42
MS = 1000 * 1000


def states_of( samples ):
    """ThreadStates with a sample every 10 ms from 0, each ( state, major faults, wait channel, system call )."""
    states = harness.ThreadStates( PID )
    states.samples = [ [ number * 10 * MS, { str( PID ): [ 'editor', state, 0, major, 0, channel, call ] }, {} ]
                       for number, ( state, major, channel, call ) in enumerate( samples ) ]
    return states


RUNNING = ( 'R', 7, '0', 'running' )
RAN_ON = ( 'R', 8, '0', 'running' )
PAGE = ( 'D', 7, 'folio_wait_bit_common', '-1' )

CASES = (
    # what, samples, the part of 0 to 120 ms which is a wait for a page, in ms
    ( 'a page from the disk', [ RUNNING ] * 2 + [ PAGE ] * 9 + [ RAN_ON ] * 2, 80 ),
    ( 'two pages', [ RUNNING ] + [ PAGE ] * 4 + [ RAN_ON ] + [ ( 'D', 8, 'folio_wait_bit_common', '-1' ) ] * 4
                   + [ ( 'R', 9, '0', 'running' ) ] * 3, 60 ),
    ( 'a read of a file', [ RUNNING ] * 2 + [ ( 'D', 7, 'folio_wait_bit_common', '0' ) ] * 9 + [ RAN_ON ] * 2, 0 ),
    ( 'an fsync', [ RUNNING ] * 2 + [ ( 'D', 7, 'jbd2_log_wait_commit', '74' ) ] * 9 + [ RUNNING ] * 2, 0 ),
    ( 'a lock', [ RUNNING ] * 2 + [ ( 'S', 7, 'futex_do_wait', '202' ) ] * 9 + [ RUNNING ] * 2, 0 ),
    ( 'work', [ RUNNING ] * 13, 0 ),
    ( 'asleep with no major fault', [ RUNNING ] * 2 + [ PAGE ] * 9 + [ RUNNING ] * 2, 0 ),
    ( 'a wait the samples do not see the end of', [ RUNNING ] * 2 + [ PAGE ] * 11, 0 ),
    ( 'no samples', [], 0 ),
)


class Watch:
    """A SchedulingDelay that saw no wait for a processor, and the interface thread run for a time."""

    def __init__( self, ran ):
        self.ran = ran

    def unexplained( self, start, end ):
        return max( end - start, self.ran )

    def run_between( self, start, end ):
        return self.ran


def main():
    failures = []
    checked = []

    def check( what, found, expected ):
        checked.append( what )

        if found != expected:
            failures.append( '%s: %r, not %r' % ( what, found, expected ) )

    for what, samples, expected in CASES:
        check( what, states_of( samples ).page_wait_between( 0, 120 * MS ) / MS, expected )

    page = states_of( CASES[0][1] )
    check( 'the part after a move was sent', page.page_wait_between( 60 * MS, 120 * MS ) / MS, 40 )
    check( 'the part before a move was handled', page.page_wait_between( 0, 60 * MS ) / MS, 40 )
    check( 'a move after it', page.page_wait_between( 110 * MS, 120 * MS ), 0 )

    moves = [ ( 0, 1, 1 ), ( 0, 2, 2 ) ]
    check( 'a move less the page', excess_waits( moves, [ 120.0, None ], Watch( 0 ), page ), [ 40.0, None ] )
    check( 'never less than the editor ran', excess_waits( moves, [ 120.0, None ], Watch( 70 * MS ), page ),
           [ 70.0, None ] )
    check( 'without samples', excess_waits( moves, [ 120.0, None ], Watch( 0 ) ), [ 120.0, None ] )
    check( 'a lock stays whole', excess_waits( moves, [ 120.0, None ], Watch( 0 ), states_of( CASES[4][1] ) ),
           [ 120.0, None ] )

    for failure in failures:
        print( failure )

    print( '%d of %d checks failed' % ( len( failures ), len( checked ) ) )
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main() )

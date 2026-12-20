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
In the suite's check mode the PCB editor prints a line to its log when its kept history text differs from a fresh
format of the board after an edit, and run_case fails the case for it (#897). This plants editor logs in a scratch
directory, as a case's editors leave them, and checks the harness's scan: a log holding the line fails, quoting it and
counting the rest; logs without it pass, and so does a scratch directory with no logs.
"""

import os
import shutil
import sys
import tempfile

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

REPORT = ( harness.HISTORY_TEXT_DIFFERENCE
           + " at byte 1234 (kept 5678, fresh 5679) near '(segment (start 10 20) (end 30 40)\\n'" )


def plant( directory, name, lines ):
    with open( os.path.join( directory, name ), 'w' ) as handle:
        handle.write( ''.join( line + '\n' for line in lines ) )


def scan( directory ):
    """None when the scan passes, else the failure's message."""
    try:
        harness.check_history_text( directory )
        return None
    except harness.CaseFailure as failure:
        return str( failure )


def main():
    problems = []
    directory = tempfile.mkdtemp( prefix = 'kicad-ui-history-text-scan-' )

    try:
        if scan( directory ) is not None:
            problems.append( 'a scratch directory with no logs failed' )

        plant( directory, 'xvfb.log', [ 'some server output' ] )
        plant( directory, 'pcb.log', [ '12:00:01: Debug: loaded', 'another line' ] )
        plant( directory, 'sch.log', [] )

        if scan( directory ) is not None:
            problems.append( 'clean logs failed: %s' % scan( directory ) )

        # The report on a line of its own among others, in the PCB editor's log
        plant( directory, 'pcb.log', [ '12:00:01: Debug: loaded', REPORT, 'another line' ] )
        message = scan( directory )

        if message is None:
            problems.append( 'a log with the report passed' )
        elif REPORT not in message or 'more' in message:
            problems.append( 'the failure does not quote the one report alone: %s' % message )

        # Reports in two editors' logs: the first, in name order, is quoted and the other counted
        plant( directory, 'kicad.log', [ REPORT.replace( '1234', '99' ) ] )
        message = scan( directory )

        if message is None or REPORT.replace( '1234', '99' ) not in message or '(and 1 more)' not in message:
            problems.append( 'two reports are not the first quoted and one more counted: %s' % message )

        # A file that is not a log is not read
        os.remove( os.path.join( directory, 'kicad.log' ) )
        plant( directory, 'pcb.log', [ 'clean' ] )
        plant( directory, 'board.kicad_pcb', [ REPORT ] )

        if scan( directory ) is not None:
            problems.append( 'a file that is not a log was read: %s' % scan( directory ) )
    finally:
        shutil.rmtree( directory )

    for problem in problems:
        print( 'FAIL: ' + problem )

    print( 'history text scan: %d problem(s)' % len( problems ) )
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit( main() )

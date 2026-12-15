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
Update From PCB Libraries (#303, Altium's T L). The case moves pad 2 of the TO-92 in the demo's own footprint library,
in its copy of the demo, so the board's three TO-92s differ from it; the KiCad libraries the other footprints name are
not installed on CI, so those show as not found. T L opens the Options (Layers To Include, every layer ticked, Include
All and Update All Footprints), captured; Enter goes on to the comparison window, captured with the first differing
component's details; Esc closes it and changes nothing.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# The pad the case moves, and how far, in millimetres
MOVED_PAD = '2'
MOVE_MM = 0.5


def move_library_pad( session ):
    """Make the session's copy of the demo move a pad of its TO-92, before the editor reads the library."""
    copy_demo = session.copy_demo

    def copy_with_moved_pad():
        directory = copy_demo()
        path = os.path.join( directory, 'libs', 'pic_programmer_fp.pretty', 'TO-92.kicad_mod' )

        with open( path, encoding = 'utf-8' ) as footprint:
            text = footprint.read()

        pad = re.compile( r'(\(pad "%s"[^(]*\(at )(-?[0-9.]+)' % MOVED_PAD )
        found = pad.search( text )
        session.check( found is not None, 'the TO-92 has no pad %s with a position' % MOVED_PAD )
        moved = '%.4f' % ( float( found.group( 2 ) ) + MOVE_MM )
        text = text[:found.start( 2 )] + moved + text[found.end( 2 ):]

        with open( path, 'w', encoding = 'utf-8' ) as footprint:
            footprint.write( text )

        return directory

    session.copy_demo = copy_with_moved_pad


def new_dialog( session, before, title ):
    def found():
        return [ window for window in session.mapped_windows()
                 if window[0] not in before and title in window[1] and window[4] > 200 ]

    return harness.wait_for( found, 30, 'the %s window' % title )[0]


def case( session, arguments ):
    move_library_pad( session )
    session.start_editor( 'pcb' )
    session.wait_idle()

    before = { window[0] for window in session.mapped_windows() }
    session.key( 't', 'l' )
    options = new_dialog( session, before, 'Update From PCB Libraries - Options' )
    session.wait_idle()
    session.check_picture( 'options', ( options[2], options[3], options[4], options[5] ) )

    before = { window[0] for window in session.mapped_windows() }
    session.key( 'Return', window = options[0] )
    comparison = new_dialog( session, before, 'Update From PCB Libraries [' )
    session.wait_idle()
    session.check_picture( 'comparison', ( comparison[2], comparison[3], comparison[4], comparison[5] ) )

    session.key( 'Escape', window = comparison[0] )
    deadline = time.monotonic() + 10 * harness.TIME_SCALE

    while time.monotonic() < deadline and comparison[0] in { window[0] for window in session.mapped_windows() }:
        time.sleep( 0.2 )

    session.check( comparison[0] not in { window[0] for window in session.mapped_windows() },
                   'Esc did not close the comparison window' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'update_from_pcb_libraries' ) )

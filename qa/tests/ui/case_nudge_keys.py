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
#
"""
Nudge keys in both editors under the Altium-style profile, as the reference recording of nudging in the schematic editor
and the PCB editor has them (issue 184). With a part selected, a plain arrow or Shift+arrow moves nothing. Ctrl+arrow
moves the selection one grid step and Ctrl+Shift+arrow ten, one undo step each. In the schematic editor the connected
wires follow, as in a drag; its step is the 50 mil grid (1.27 mm), and the saved file is read back after each key. In the
PCB editor the step is the snap grid of the demo board (0.5 mm).
"""

import collections
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


SYMBOL_PATTERN = re.compile( r'\(symbol\s+\(lib_id\s+"([^"]+)"\)\s+\(at\s+(-?[\d.]+)\s+(-?[\d.]+)\s+(-?[\d.]+)\)' )
WIRE_PATTERN = re.compile( r'\(wire\s+\(pts\s+\(xy\s+(-?[\d.]+)\s+(-?[\d.]+)\)\s+\(xy\s+(-?[\d.]+)\s+(-?[\d.]+)\)' )
# a footprint carries its position as (at x y) in the demo file and as (transform (translate x y) ...) once saved
FOOTPRINT_PATTERN = re.compile( r'\(footprint\s+"([^"]+)"\s+\(layer\s+"[^"]+"\)\s+\(uuid\s+"[^"]+"\)\s+'
                                r'(?:\(at|\(transform\s+\(translate)\s+(-?[\d.]+)\s+(-?[\d.]+)' )

# the step of one Ctrl+arrow in millimeters, the multiple one Ctrl+Shift+arrow makes of it, per editor
STEP_MILLIMETERS = { 'eeschema': 1.27, 'pcbnew': 0.5 }
FAST_MULTIPLE = 10
# keys that must move nothing
PLAIN_KEYS = ( 'Right', 'Left', 'Up', 'Down', 'shift+Right', 'shift+Left', 'shift+Up', 'shift+Down' )


def positions( path, editor ):
    """The parts of a saved file as a count of ( name, x, y ), and the wires as a count of endpoint quadruples."""
    with open( path, 'r' ) as handle:
        text = handle.read()

    if editor == 'eeschema':
        parts = collections.Counter( ( name, float( x ), float( y ) ) for name, x, y, angle in SYMBOL_PATTERN.findall( text ) )
        wires = collections.Counter( tuple( float( value ) for value in wire ) for wire in WIRE_PATTERN.findall( text ) )
        return parts, wires

    return collections.Counter( ( name, float( x ), float( y ) ) for name, x, y in FOOTPRINT_PATTERN.findall( text ) ), None


def single_move( before, after ):
    """The ( dx, dy ) the one part that differs between two saves moved by; fails when anything else changed."""
    removed = before - after
    added = after - before
    if sum( removed.values() ) != 1 or sum( added.values() ) != 1:
        raise harness.CaseFailure( 'expected one part to move, saw %d removed and %d added' %
                                   ( sum( removed.values() ), sum( added.values() ) ) )

    ( name, x, y ), = removed
    ( new_name, new_x, new_y ), = added
    if name != new_name:
        raise harness.CaseFailure( 'the part changed from %s to %s' % ( name, new_name ) )

    return new_x - x, new_y - y


def case( session, arguments ):
    editor = arguments.editor
    session.start_editor( editor )
    step = STEP_MILLIMETERS[editor]
    state = { 'saved': positions( session.project_path, editor ) }
    session.check( state['saved'][0], 'found no parts in the demo file' )
    original = state['saved']

    def save_and_read():
        """Save the modified file and return the part positions and wires as they now stand."""
        session.wait_editor_quiet()
        session.check( re.search( r'^\*', session.window_title() ), 'the title does not show the file as modified' )
        session.key( 'ctrl+s' )
        session.wait_no_title( r'^\*', 20 )
        return positions( session.project_path, editor )

    def check_moved( label, expected_x, expected_y ):
        after = save_and_read()
        dx, dy = single_move( state['saved'][0], after[0] )
        session.check( abs( dx - expected_x ) < 0.001 and abs( dy - expected_y ) < 0.001,
                       '%s moved the part by (%.3f, %.3f) mm, expected (%.3f, %.3f)' %
                       ( label, dx, dy, expected_x, expected_y ) )
        return after

    session.click( *session.position( editor, 'symbol_click' if editor == 'eeschema' else 'footprint_click' ) )

    # a plain arrow and Shift+arrow move nothing, and do not even mark the file as modified
    for key in PLAIN_KEYS:
        session.key( key )
        session.wait_editor_quiet()
        session.check( not re.search( r'^\*', session.window_title() ), '%s modified the file' % key )

    # Ctrl+arrow: one grid step, one undo step; in the schematic editor the wires follow
    session.key( 'ctrl+Right' )
    after_one = check_moved( 'Ctrl+Right', step, 0.0 )

    if editor == 'eeschema':
        removed = state['saved'][1] - after_one[1]
        added = after_one[1] - state['saved'][1]
        session.check( removed and added, 'no wire followed the part after Ctrl+Right' )

    state['saved'] = after_one

    session.key( 'ctrl+Up' )
    after_two = check_moved( 'Ctrl+Up', 0.0, -step )
    state['saved'] = after_two

    # Ctrl+Shift+arrow: ten steps in both editors (the recording did not measure it in the schematic editor)
    session.key( 'ctrl+shift+Right' )
    after_fast = check_moved( 'Ctrl+Shift+Right', FAST_MULTIPLE * step, 0.0 )
    state['saved'] = after_fast

    # one undo per nudge: each undo reverts exactly one of the three, newest first
    expected_undos = ( ( -FAST_MULTIPLE * step, 0.0, after_two ), ( 0.0, step, after_one ) )

    for number, ( undo_x, undo_y, previous ) in enumerate( expected_undos, 1 ):
        session.key( 'ctrl+z' )
        after_undo = save_and_read()
        dx, dy = single_move( state['saved'][0], after_undo[0] )
        session.check( abs( dx - undo_x ) < 0.001 and abs( dy - undo_y ) < 0.001,
                       'undo %d moved the part by (%.3f, %.3f) mm, expected (%.3f, %.3f)' %
                       ( number, dx, dy, undo_x, undo_y ) )
        session.check( after_undo[0] == previous[0] and after_undo[1] == previous[1],
                       'undo %d did not restore the part and wires of the earlier nudge' % number )
        state['saved'] = after_undo

    session.key( 'ctrl+z' )
    after_last = save_and_read()
    dx, dy = single_move( state['saved'][0], after_last[0] )
    session.check( abs( dx + step ) < 0.001 and abs( dy ) < 0.001,
                   'undo 3 moved the part by (%.3f, %.3f) mm, expected (%.3f, 0)' % ( dx, dy, -step ) )
    session.check( after_last[0] == original[0] and after_last[1] == original[1],
                   'three undos did not restore the part and wires as they were' )


def add_arguments( parser ):
    parser.add_argument( '--editor', required = True, choices = ( 'eeschema', 'pcbnew' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'nudge_keys', add_arguments ) )

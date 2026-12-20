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
Refill after an edit (#873): the three Preferences options that refill pours when an edit leaves them out of date, set
at launch (`editing.auto_fill_zones`, `editing.repour_after_modification` and `editing.repour_dependent_polygons`, all
off by default), each through the real editor. One scenario per option set; the unit tests of what a commit refills are
`POLYGON_POURS::PoursToRefillAfterCommit`.

The board has two pours on F.Cu, GND (A) and VCC (B), both with fills saved in the file, and two SIG tracks outside
both. Two edits, each followed by Repour All (T G A):

1. The first track is moved (M M) into A. A is damaged by the edit, and is not a pour the edit modified: only the
   dependent option (or the auto refill) refills it, so a fresh fill has a hole around the track that the old one lacks.
2. Pour B is moved (M M) onto the second track. B is a pour the edit modified: the modified option (or the auto refill)
   refills it. A fresh fill has a hole around the track that the moved old fill lacks.

Each pour's fill is read from the file the editor saves, before the Repour All and after it. "Refilled by the option" is
those two equal, and "left alone" is those two different (the Repour All then changed the fill), so a left pour is a
fill that really was out of date. A pour that is left is also checked to be the fill it was before the edit, and one
that is refilled to be a new one.

    scenario   A, after edit 1   B, after edit 2
    off        left              left
    modified   left              refilled
    dependent  refilled          left (not checked: #882)
    auto       refilled          refilled

Only the dependent option should leave B alone, and it refills B too (#882: the commit's before-image of B is damaged
and counted as a dependent pour). The case does not check that cell until #882 is fixed, and does not stand for the
behavior either way; the edit itself is still checked to have moved B.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_FILE = 'pour_refill.kicad_pcb'

# The three options, set at launch. Every scenario names which are on; the scenarios' pours are checked against the
# table above
SCENARIOS = {
    'off': {},
    'modified': { 'repour_after_modification': True },
    'dependent': { 'repour_dependent_polygons': True },
    'auto': { 'auto_fill_zones': True },
}

# What each scenario must do to the pour A (edit 1) and the pour B (edit 2): True is refilled by the option, False is
# left alone, and None is not checked (#882)
EXPECTED_A_REFILLED = { 'off': False, 'modified': False, 'dependent': True, 'auto': True }
EXPECTED_B_REFILLED = { 'off': False, 'modified': True, 'dependent': None, 'auto': True }

# Window coordinates after zoom-to-fit, 23.6 pixels to the millimeter (the board's corner 100,100 is at 55,150)
# The first track, vertical at x 123 mm between the pours, and the point on it that is picked up; it is carried 10 mm
# left, into the pour A (x 102 to 118 mm)
FIRST_TRACK = ( 598, 450 )
FIRST_TRACK_MOVED_TO = ( 362, 450 )
# The pour B's top edge (y 102 mm), where a click selects it, and where it is carried: 10 mm down, onto the second
# track (vertical at x 133 mm, from y 116 mm), which lies below B before the move
POUR_B_EDGE = ( 834, 198 )
POUR_B_MOVED_TO = ( 834, 434 )
BOARD_REGION = ( 36, 205, 984, 700 )

ZONE_BLOCK = re.compile( r'^\t\(zone\b.*?^\t\)$', re.MULTILINE | re.DOTALL )
ZONE_NAME = re.compile( r'\(name "([^"]*)"\)' )
FILLED_POLYGON = re.compile( r'\(filled_polygon\b.*?^\t\t\)$', re.MULTILINE | re.DOTALL )


def fills( session ):
    """Save the board and read each pour's fill back from the file: {pour name: its filled polygons' text}."""
    saved_before = os.stat( session.project_path ).st_mtime_ns
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.stat( session.project_path ).st_mtime_ns != saved_before, 20, 'the board to be saved' )
    session.wait_no_title( r'^\*', 20 )

    with open( session.project_path, 'r' ) as handle:
        text = handle.read()

    result = {}

    for block in ZONE_BLOCK.findall( text ):
        result[ZONE_NAME.search( block ).group( 1 )] = '\n'.join( FILLED_POLYGON.findall( block ) )

    session.check( sorted( result ) == [ 'GND pour', 'VCC pour' ], 'the board holds the pours %s' % sorted( result ) )
    return result


def repour_all( session ):
    """Tools, Polygon Pours, Repour All (T G A)"""
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )


def check_pour( session, name, is_refilled_expected, earlier, edited, repoured ):
    """
    `earlier` is the pour's fill before the edit, `edited` right after it, and `repoured` after a Repour All. A pour the
    edit refilled has the fill a Repour All gives; one it left alone still has the old fill.
    """
    session.check( edited[name] and repoured[name], '%s has no fill saved' % name )

    if name == 'VCC pour':
        session.check( edited[name] != earlier[name], 'the edit did not move %s' % name )

    if is_refilled_expected is None:
        print( '%s: not checked (#882)' % name )
        return

    option_text = 'refilled by the option' if is_refilled_expected else 'left alone'

    if is_refilled_expected:
        session.check( edited[name] == repoured[name],
                       '%s was not refilled by the option: Repour All changed it' % name )
    else:
        session.check( edited[name] != repoured[name], '%s was refilled, and should have been left alone' % name )

    if name == 'GND pour':
        # the edit left the old fill (the track is not in it) or the option put a new one in
        session.check( ( edited[name] != earlier[name] ) == is_refilled_expected,
                       '%s should have been %s, and its fill %s the one before the edit'
                       % ( name, option_text, 'equals' if edited[name] == earlier[name] else 'differs from' ) )

    print( '%s: %s (as expected)' % ( name, option_text ) )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    options = { 'auto_fill_zones': False, 'repour_after_modification': False, 'repour_dependent_polygons': False }
    options.update( SCENARIOS[arguments.scenario] )
    session.start_editor( 'pcb', project_file = BOARD_FILE, extra_editor = { 'editing': options } )

    initial = fills( session )

    # Edit 1: the first track into the pour A
    session.click( *FIRST_TRACK )
    session.wait_idle( BOARD_REGION )
    session.key( 'm', 'm' )
    session.wait_idle( BOARD_REGION )
    session.carry( FIRST_TRACK, FIRST_TRACK_MOVED_TO, steps = 8 )
    session.click( *FIRST_TRACK_MOVED_TO )
    session.key( 'Escape', 'Escape' )
    session.wait_idle( BOARD_REGION )
    edited_a = fills( session )
    repour_all( session )
    repoured_a = fills( session )
    check_pour( session, 'GND pour', EXPECTED_A_REFILLED[arguments.scenario], initial, edited_a, repoured_a )

    # Edit 2: the pour B onto the second track. The board holds the fills Repour All made
    session.click( *POUR_B_EDGE )
    session.wait_idle( BOARD_REGION )
    session.key( 'm', 'm' )
    session.wait_idle( BOARD_REGION )
    session.carry( POUR_B_EDGE, POUR_B_MOVED_TO, steps = 8 )
    session.click( *POUR_B_MOVED_TO )
    session.key( 'Escape', 'Escape' )
    session.wait_idle( BOARD_REGION )
    edited_b = fills( session )
    repour_all( session )
    repoured_b = fills( session )
    check_pour( session, 'VCC pour', EXPECTED_B_REFILLED[arguments.scenario], repoured_a, edited_b, repoured_b )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'pour_refill_after_edit', add_arguments, demo = 'pour_refill' ) )

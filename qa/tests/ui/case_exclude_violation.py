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
Excluding a violation and removing the exclusion (#1008), by both routes, each checked in the saved project file:

- The object: the right-click Violations submenu of a track lists its excluded violation, and the detail box that the
  entry opens has Remove Exclusion, then Exclude in the same place.
- The marker: after the project is closed and opened again, the excluded marker is right-clicked, and its Violations
  submenu has Remove Exclusion, then Exclude Marker.

The project is opened with one exclusion in it, between that track and a pad of R14, so no design rule check is run. Its
marker is at the board's absolute origin, off the board, where J A puts the pointer and nothing else is under it.
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

ZOOM_IN_BUTTON = ( 417, 45 )
DETAIL_TITLE = r'^Violation Details'

# The track that runs down beside R14 at the nearer zoom, clicked between the boxes of R14 and R8: where a part is under
# the pointer too, a second click at the same spot selects the part
TRACK = ( 298, 456 )
# The two objects of the exclusion: that track, and pad 1 of R14
OBJECT_IDS = [ '9da27a3c-3a0f-4e9b-be25-4698c7b3039d', 'd39fad1c-34ae-4e8c-bf85-59d1cd790931' ]

# The right-click menu opened at the track: its Violations entry, and the first entry of the submenu beside it, as in
# case_violation_hover.py
VIOLATIONS_ENTRY = ( 365, 928 )
FIRST_VIOLATION = ( 760, 928 )
SUBMENU_REGION = ( 640, 915, 300, 28 )

DETAIL_REGION = ( 413, 372, 770, 255 )
# Beside Open Rule, and as wide for Exclude as for Remove Exclusion
EXCLUDE_BUTTON = ( 570, 604 )

# From the marker's tip into its body
INTO_MARKER = 6

# What the editor shows by default, and the excluded markers, so that one can be clicked
VISIBLE_ITEMS = [ 'vias', 'footprint_text', 'footprint_anchors', 'ratsnest', 'grid', 'footprints_front',
                  'footprints_back', 'footprint_values', 'footprint_references', 'tracks', 'drc_errors',
                  'drawing_sheet', 'bitmaps', 'pads', 'zones', 'drc_warnings', 'drc_exclusions',
                  'locked_item_shadows', 'conflict_shadows', 'shapes' ]


def project_file( directory, extension ):
    return os.path.join( directory, 'pic_programmer.' + extension )


def add_exclusion( directory ):
    """Write the exclusion as the editor does: a position of 0, 0 is left empty."""
    with open( project_file( directory, 'kicad_pro' ), encoding = 'utf-8' ) as handle:
        project = json.load( handle )

    project['board']['design_settings']['drc_exclusions'] = [ {
        'marker': { 'error_type': 'DRCET_CLEARANCE', 'marker_type': 'MT_DRC', 'position': {},
                    'items': [ { 'value': item } for item in OBJECT_IDS ] } } ]

    with open( project_file( directory, 'kicad_pro' ), 'w', encoding = 'utf-8' ) as handle:
        json.dump( project, handle, indent = 2 )

    with open( project_file( directory, 'kicad_prl' ), 'w', encoding = 'utf-8' ) as handle:
        json.dump( { 'board': { 'visible_items': VISIBLE_ITEMS },
                     'meta': { 'filename': 'pic_programmer.kicad_prl', 'version': 7 } }, handle, indent = 2 )


def saved_exclusions( session ):
    """Save, and return the objects of each exclusion in the project file."""
    session.wait_title( r'^\*' )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 60 )

    with open( project_file( session.project_directory, 'kicad_pro' ), encoding = 'utf-8' ) as handle:
        exclusions = json.load( handle )['board']['design_settings']['drc_exclusions']

    return [ [ item['value'] for item in exclusion['marker']['items'] ] for exclusion in exclusions ]


def open_detail( session ):
    """Right-click the track, and open its one violation from the Violations submenu."""
    session.click( TRACK[0], TRACK[1], button = 3 )
    session.wait_idle( None )
    before = session.capture( 'menu', SUBMENU_REGION )
    session.move( *VIOLATIONS_ENTRY )
    session.wait_for_change( SUBMENU_REGION, before )
    session.wait_idle( SUBMENU_REGION )
    session.click( *FIRST_VIOLATION )
    harness.wait_for( lambda: session.search_windows( DETAIL_TITLE ), 15, 'the violation detail box' )
    session.wait_idle( None )


def press_exclude_button( session ):
    before = session.capture( 'detail', DETAIL_REGION )
    session.click( *EXCLUDE_BUTTON )
    session.wait_for_change( DETAIL_REGION, before )
    session.wait_idle( DETAIL_REGION )


def close_detail( session ):
    session.key( 'Escape', refocus = False )
    harness.wait_for( lambda: not session.search_windows( DETAIL_TITLE ), 10, 'the detail box to close' )


def run_marker_command( session, point ):
    """
    Right-click the marker and run the first command of its Violations submenu that is not grayed: Exclude Marker, or
    Remove Exclusion for an excluded marker. From the menu's end, Up passes Properties and Preferences.
    """
    known = [ window[0] for window in session.mapped_windows() ]
    session.click( point[0], point[1], button = 3 )
    session.wait_for_popup( known )
    session.wait_idle( None )
    session.key( 'Up', 'Up', 'Up', refocus = False )
    session.wait_idle( None )
    session.key( 'Right', refocus = False )
    session.wait_idle( None )
    session.key( 'Return', refocus = False )
    session.wait_for_popup_gone( known )
    session.wait_idle( None )


def zoom_in( session ):
    for _ in range( 3 ):
        session.click( *ZOOM_IN_BUTTON )
        session.wait_idle( None )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_exclusion():
        directory = original_copy()
        add_exclusion( directory )
        return directory

    session.copy_demo = copy_with_exclusion
    session.start_editor( 'pcb' )
    zoom_in( session )

    # The object: its excluded violation is listed, and is a violation again after Remove Exclusion
    open_detail( session )
    session.check_picture( 'excluded', DETAIL_REGION )
    press_exclude_button( session )
    session.check_picture( 'restored', DETAIL_REGION )
    close_detail( session )
    session.check( saved_exclusions( session ) == [], 'the exclusion removed in the detail box is in the saved file' )

    session.key( 'Escape' )
    open_detail( session )
    press_exclude_button( session )
    close_detail( session )
    saved = saved_exclusions( session )
    session.check( saved == [ OBJECT_IDS ], 'the violation excluded in the detail box was saved as %r' % ( saved, ) )

    # The same project opened again: the violation is excluded, or Remove Exclusion would not be the command that runs
    session.close_window( session.window_id )
    harness.wait_for( lambda: session.editor.poll() is not None, 60, 'the editor to close' )
    directory = session.project_directory
    session.copy_demo = lambda: directory
    session.start_editor( 'pcb', is_infobar_shown = False )

    start = session.pointer()
    session.key( 'j', 'a' )
    harness.wait_for( lambda: session.pointer() != start, 15, 'the pointer to move to the origin' )
    session.wait_idle( None )
    x, y = session.pointer()
    marker = ( x + INTO_MARKER, y + INTO_MARKER )

    run_marker_command( session, marker )
    session.check( saved_exclusions( session ) == [], 'the exclusion removed from the marker is in the saved file' )

    run_marker_command( session, marker )
    saved = saved_exclusions( session )
    session.check( saved == [ OBJECT_IDS ], 'the marker excluded was saved as %r' % ( saved, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'exclude_violation' ) )

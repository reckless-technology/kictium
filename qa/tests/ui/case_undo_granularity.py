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
Undo granularity (#300): in the PCB editor one Ctrl+Z undoes each of these as a whole, and Ctrl+Y does it again. A whole
component move, a whole interactive route (three fixing clicks, a via and the click on the target pad), a whole polygon
pour placement, a whole Repour All, a whole re-annotation. The board is read from the file the editor saves after each
step (item counts and the component positions), so the case does not depend on a picture, and the Edit menu's labels
are checked last: plain "Undo" and "Redo", and "Nothing to Redo" when there is nothing to redo.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# the pads of J1 and J2, which the route joins, and the part J3 that is moved (window coordinates after zoom-to-fit)
J1_PAD = ( 173, 385 )
J2_PAD = ( 881, 740 )
J3_PART = ( 527, 267 )
REANNOTATE_BUTTON = ( 880, 791 )
REANNOTATE_OK = ( 800, 581 )
PLACE_MENU = ( 212, 14 )
PLACE_COMPONENT = ( 261, 95 )
CHOOSER_OK = ( 820, 658 )
PLACED_AT = ( 500, 450 )
EDIT_MENU = ( 59, 14 )
EDIT_MENU_REGION = ( 0, 0, 330, 120 )
EMPTY_SPACE = ( 400, 800 )
MOVED_TO = ( 640, 330 )
BOARD_REGION = ( 36, 105, 984, 800 )
# the corners of a polygon pour, in the empty right half of the board
POUR_CORNERS = ( ( 700, 200 ), ( 900, 200 ), ( 900, 450 ), ( 700, 450 ) )

SEGMENT = re.compile( r'^\s*\(segment\b', re.MULTILINE )
VIA = re.compile( r'^\s*\(via\b', re.MULTILINE )
ZONE = re.compile( r'^\s*\(zone\b', re.MULTILINE )
FILLED = re.compile( r'\(filled_polygon\b' )
PART_POSITION = re.compile( r'\(translate\s+([-\d.]+)\s+([-\d.]+)\)' )
REFERENCE = re.compile( r'\(property\s+"Reference"\s+"([^"]*)"' )


def board_state( session ):
    """Save the board and read it back: what undo and redo are judged by."""
    # A board that is not modified has no '*' in its title to wait for, so the save itself is waited for: the editor
    # writes a new file (a rename over the old one). Reading the old file instead gave a start state with no saved
    # positions whenever a loaded machine was slow to save (#590).
    saved_before = os.stat( session.project_path ).st_mtime_ns
    session.key( 'ctrl+s' )
    harness.wait_for( lambda: os.stat( session.project_path ).st_mtime_ns != saved_before, 20, 'the board to be saved' )
    session.wait_no_title( r'^\*', 20 )

    with open( session.project_path, 'r' ) as handle:
        text = handle.read()

    if os.environ.get( 'UNDO_DEBUG' ):
        open( os.environ['UNDO_DEBUG'], 'w' ).write( text )

    return { 'segments': len( SEGMENT.findall( text ) ), 'vias': len( VIA.findall( text ) ),
             'zones': len( ZONE.findall( text ) ), 'filled': len( FILLED.findall( text ) ),
             'positions': tuple( PART_POSITION.findall( text ) ), 'references': tuple( REFERENCE.findall( text ) ) }


def tool_message( session, name ):
    return session.capture( name, session.region( 'pcb_tool_message' ) )


def end_command( session, idle ):
    """
    Esc until the status bar's tool message is the one that was left when the last command ended (a command may take two
    Esc to end): `idle` is that picture, or None the first time, when two Esc are pressed and the message left is
    returned.
    """
    if idle is None:
        session.key( 'Escape', 'Escape', 'Escape' )  # the third clears the selection that the command leaves
        session.wait_idle()
        return tool_message( session, 'idle_tool_message' )

    for attempt in range( 4 ):
        session.key( 'Escape' )
        session.wait_idle()

        if not session.pictures_differ( idle, tool_message( session, 'tool_message' ) ):
            return idle

    session.check( False, 'the command did not end' )


def check_edit_menu( session, name ):
    session.click( *EDIT_MENU )
    session.wait_idle( EDIT_MENU_REGION )
    session.check_picture( name, EDIT_MENU_REGION )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )


def click_and_settle( session, x, y ):
    session.click( x, y )
    session.wait_idle( BOARD_REGION )


def undo_and_redo( session, name, before, after ):
    """One Ctrl+Z must give back `before` exactly, and one Ctrl+Y must give `after` again."""
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    undone = board_state( session )
    session.check( undone == before, 'one undo did not undo the whole %s: expected %s, saw %s' % ( name, before, undone ) )

    session.key( 'ctrl+y' )
    session.wait_idle( BOARD_REGION )
    redone = board_state( session )
    session.check( redone == after, 'one redo did not redo the whole %s: expected %s, saw %s' % ( name, after, redone ) )


def case( session, arguments ):
    session.start_editor( 'pcb', project_file = 'undo_granularity.kicad_pcb' )
    start = board_state( session )

    # Re-annotation (Tools, Re-Annotate): numbered by position, J3 sits left of J2 and the two swap numbers
    session.key( 't', 'n' )
    session.wait_for_window( r'Re-?Annotate' )
    session.click( *REANNOTATE_BUTTON )
    session.wait_idle()
    session.click( *REANNOTATE_OK )  # the message that says how many designators changed
    session.wait_idle()
    reannotated = board_state( session )
    session.check( reannotated['references'] != start['references'], 'the re-annotation changed no reference: %s' % ( start, ) )
    undo_and_redo( session, 're-annotation', start, reannotated )

    # A component move: pick J3 up, carry it, click
    session.key( 'm', 'c' )
    session.click( *J3_PART )
    session.carry( J3_PART, MOVED_TO )
    session.click( *MOVED_TO )
    idle = end_command( session, None )
    moved = board_state( session )
    session.check( moved['positions'] != reannotated['positions'], 'the move did not move the part' )
    undo_and_redo( session, 'component move', reannotated, moved )

    # An interactive route: three fixing clicks, a via (which changes the layer), a second via back, the target pad
    click_and_settle( session, *EMPTY_SPACE )  # a click on nothing clears the selection the move left, which a route would start from
    session.move( *J1_PAD )
    session.key( 'ctrl+w' )
    session.wait_idle( BOARD_REGION )
    click_and_settle( session, *J1_PAD )

    for point in ( ( 300, 385 ), ( 300, 600 ), ( 500, 600 ) ):
        click_and_settle( session, *point )

    session.key( 'KP_Multiply' )
    session.wait_idle( BOARD_REGION )
    click_and_settle( session, 600, 600 )
    session.move( 700, 650 )
    session.wait_idle( BOARD_REGION )
    session.key( 'KP_Multiply' )
    session.wait_idle( BOARD_REGION )
    click_and_settle( session, 700, 650 )
    session.move( 760, 700 )
    session.wait_idle( BOARD_REGION )
    click_and_settle( session, *J2_PAD )

    session.wait_idle()
    session.capture( 'route_done', ( 0, 0, 1600, 1000 ) )
    end_command( session, idle )
    routed = board_state( session )
    session.check( routed['segments'] >= 4 and routed['vias'] >= 1,
                   'the route placed %d segments and %d vias' % ( routed['segments'], routed['vias'] ) )
    undo_and_redo( session, 'interactive route', moved, routed )
    end_command( session, idle )

    # A polygon pour: P G and the corners, a double click ends it. A polygon pour asks for no properties dialog (its
    # properties are in the Properties panel), and while it is placed the tool keeps the pointer on the canvas (#876)
    session.key( 'p', 'g' )
    session.wait_idle( BOARD_REGION )
    click_and_settle( session, *POUR_CORNERS[0] )

    for corner in POUR_CORNERS[1:3]:
        click_and_settle( session, *corner )

    session.double_click( *POUR_CORNERS[3] )
    session.wait_idle()
    end_command( session, idle )
    poured = board_state( session )
    session.check( poured['zones'] == routed['zones'] + 1, 'the pour placed %d zones' % ( poured['zones'] - routed['zones'] ) )
    undo_and_redo( session, 'polygon pour placement', routed, poured )
    end_command( session, idle )

    # Repour All (Tools, Polygon Pours): fills every pour, and one undo takes every fill away
    session.key( 't', 'g' )
    session.wait_idle()
    session.key( 'a' )
    session.wait_idle()
    repoured = board_state( session )
    session.check( repoured['filled'] > poured['filled'], 'Repour All filled nothing' )
    undo_and_redo( session, 'Repour All', poured, repoured )
    end_command( session, idle )

    # A component placement: the chooser from Place, Component, a click
    session.click( *PLACE_MENU )
    session.click( *PLACE_COMPONENT )
    session.wait_idle()
    session.click( *CHOOSER_OK )
    session.wait_idle()
    click_and_settle( session, *PLACED_AT )
    end_command( session, idle )
    placed = board_state( session )
    session.check( len( placed['positions'] ) == len( repoured['positions'] ) + 1,
                   'the placement added %d parts' % ( len( placed['positions'] ) - len( repoured['positions'] ) ) )
    undo_and_redo( session, 'component placement', repoured, placed )

    # The Edit menu says plain "Undo" and "Redo", and "Nothing to Redo" when there is nothing to redo
    check_edit_menu( session, 'edit_menu_nothing_to_redo' )
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    check_edit_menu( session, 'edit_menu_redo' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'undo_granularity', demo = 'undo_granularity' ) )

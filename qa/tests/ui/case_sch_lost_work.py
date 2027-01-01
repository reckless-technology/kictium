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
Moving things in the schematic editor must not lose work (#1156): a drop on a sheet symbol, moving a group, moving a
single member out of a group, dragging the wires of a group along, undoing a trim at the end of a drag, dragging onto
a sheet, and the keys pressed while a move is in progress.  Each scenario edits the sch_lost_work project and reads
what it saved.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions, zoomed to fit: the labels sit just right of their anchors
LONE_POINT = ( 458, 323 )      # the label D0
GA_POINT = ( 458, 406 )        # in the group PAIR
NET_POINT = ( 620, 657 )       # in the group TAGGED, the wire ends at its anchor
WIRE_MIDDLE = ( 512, 573 )     # the middle of the lone horizontal wire
SHEET_POINT = ( 1014, 406 )    # the middle of the sheet symbol
EMPTY_POINT = ( 760, 200 )


def read( session, name ):
    with open( os.path.join( session.project_directory, name ), 'r' ) as handle:
        return handle.read()


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    return read( session, 'sch_lost_work.kicad_sch' ), read( session, 'child.kicad_sch' )


def labels( text ):
    """The global labels of a saved sheet, name to anchor in millimeters."""
    return { name: ( float( x ), float( y ) ) for name, x, y in
             re.findall( r'\(global_label "([^"]*)"\s*\(shape \w+\)\s*\(at ([-\d.]+) ([-\d.]+)', text ) }


def wires( text ):
    return [ tuple( float( value ) for value in found ) for found in
             re.findall( r'\(wire\s*\(pts\s*\(xy ([-\d.]+) ([-\d.]+)\)\s*\(xy ([-\d.]+) ([-\d.]+)\)', text ) ]


def group_members( text, name ):
    """The number of members of a saved group, or None when the sheet has no such group."""
    found = re.search( r'\(group "%s".*?\(members([^)]*)\)' % name, text, re.DOTALL )
    return len( re.findall( r'"[^"]+"', found.group( 1 ) ) ) if found else None


def drag( session, start, end ):
    """Select what is at start and drag it, keeping its connections."""
    session.click( *start )
    session.wait_idle()
    session.drag( start[0], start[1], end[0], end[1] )
    session.wait_idle()


def pick_up( session, key, start, end ):
    """Point at start, take what is there with the command on key, and carry it to end."""
    session.move( *start )
    session.wait_idle()
    session.key( key )
    session.wait_idle()
    session.carry( start, end )
    session.wait_idle()


def move( session, start, end ):
    """Move (not drag) what is at start to end: only a move drops into a sheet symbol."""
    pick_up( session, 'F6', start, end )
    session.click( *end )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()


def drop_can_be_undone( session ):
    """An item dropped on a sheet comes back to where it was, not to where it landed on the other sheet."""
    before = labels( read( session, 'sch_lost_work.kicad_sch' ) )['D0']
    move( session, LONE_POINT, SHEET_POINT )
    session.key( 'ctrl+z' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()
    root = read( session, 'sch_lost_work.kicad_sch' )
    session.check( labels( root ).get( 'D0' ) == before,
                   'undo did not put the dropped label back: %s became %s' % ( before, labels( root ).get( 'D0' ) ) )


def group_moves_whole( session ):
    before = labels( read( session, 'sch_lost_work.kicad_sch' ) )
    move( session, GA_POINT, SHEET_POINT )
    root, child = save( session )
    session.check( set( labels( child ) ) >= { 'GA', 'GB' }, 'the members of the group did not go with it: %s'
                   % sorted( labels( child ) ) )
    session.check( not { 'GA', 'GB' } & set( labels( root ) ), 'members of the group were left on the root sheet' )
    session.check( group_members( child, 'PAIR' ) == 2, 'the group on the child sheet does not hold both labels' )
    session.key( 'ctrl+z' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    root = read( session, 'sch_lost_work.kicad_sch' )
    session.check( labels( root ) == before, 'undo did not put the group back: %s became %s' % ( before, labels( root ) ) )
    session.check( group_members( root, 'PAIR' ) == 2, 'undo did not restore the group' )


def member_leaves_group( session ):
    """One member, taken out of its entered group and dropped on a sheet, is no longer in the group."""
    session.double_click( *GA_POINT )
    session.wait_idle()
    session.click( *GA_POINT )
    session.wait_idle()
    move( session, GA_POINT, SHEET_POINT )
    session.key( 'Escape', 'Escape' )
    session.wait_idle()
    root, child = save( session )
    session.check( 'GA' in labels( child ), 'the member did not go to the child sheet' )
    session.check( 'GB' in labels( root ), 'the other member did not stay on the root sheet' )
    session.check( group_members( root, 'PAIR' ) in ( None, 1 ), 'the group still holds the member that left it' )
    session.key( 'ctrl+z' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    root = read( session, 'sch_lost_work.kicad_sch' )
    session.check( group_members( root, 'PAIR' ) == 2, 'undo did not put the member back into the group: %s'
                   % group_members( root, 'PAIR' ) )


def group_keeps_wires( session ):
    drag( session, NET_POINT, ( NET_POINT[0], NET_POINT[1] + 66 ) )
    root, _ = save( session )
    anchor = labels( root )['NET']
    ends = [ wire[0:2] for wire in wires( root ) ] + [ wire[2:4] for wire in wires( root ) ]
    session.check( anchor != ( 101.6, 152.4 ), 'the group did not move' )
    session.check( anchor in ends, 'the wire attached to the group was left behind: %s not in %s' % ( anchor, ends ) )


def undo_restores_trim( session ):
    """
    Break a wire with free ends, place the piece and break again: the finished piece is trimmed as a stub, and undo
    must bring the whole wire back as it was.
    """
    before = sorted( wires( read( session, 'sch_lost_work.kicad_sch' ) ) )
    first = ( WIRE_MIDDLE[0], WIRE_MIDDLE[1] + 50 )
    second = ( WIRE_MIDDLE[0] + 100, WIRE_MIDDLE[1] - 100 )
    pick_up( session, 'F9', WIRE_MIDDLE, first )
    session.click( *first )
    session.wait_idle()
    session.carry( first, second )
    session.double_click( *second )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()
    session.key( 'ctrl+z' )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    after = sorted( wires( read( session, 'sch_lost_work.kicad_sch' ) ) )
    session.check( after == before, 'undo did not restore the wires: %s became %s' % ( before, after ) )


def escape_undoes_increment( session ):
    """An increment key pressed during a move belongs to the move: Esc leaves the document unchanged."""
    pick_up( session, 'F7', LONE_POINT, EMPTY_POINT )
    session.key( 'F8' )
    session.wait_idle()
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle()
    session.check( not session.window_title().startswith( '*' ),
                   'Esc left the document modified after an increment made during the move' )
    root, _ = save( session )
    session.check( 'D0' in labels( root ), 'Esc did not undo the increment: %s' % sorted( labels( root ) ) )
    # The item stays picked up through several increments, and the drop keeps them
    pick_up( session, 'F7', LONE_POINT, EMPTY_POINT )
    session.key( 'F8' )
    session.wait_idle()
    session.key( 'F8' )
    session.wait_idle()
    session.click( *EMPTY_POINT )
    session.wait_idle()
    session.key( 'Escape' )
    root, _ = save( session )
    session.check( 'D2' in labels( root ) and labels( root )['D2'] != ( 50.8, 50.8 ),
                   'the moved label did not keep two increments: %s' % labels( root ) )


def delete_does_not_drop( session ):
    """Delete pressed while moving over a sheet symbol deletes the item; it must not move into the sheet."""
    pick_up( session, 'F6', LONE_POINT, SHEET_POINT )
    session.key( 'Delete' )
    session.wait_idle()
    root, child = save( session )
    session.check( '(sheet\n' in root, 'Delete removed the sheet symbol under the pointer' )
    session.check( 'D0' not in labels( child ), 'Delete dropped the label into the sheet' )
    session.check( 'D0' not in labels( root ), 'Delete did not delete the label' )


def drag_drops_into_sheet( session ):
    """An item with nothing to stretch, dragged onto a sheet symbol, drops into the sheet as a moved one does."""
    pick_up( session, 'F7', LONE_POINT, SHEET_POINT )
    session.click( *SHEET_POINT )
    session.wait_idle()
    root, child = save( session )
    session.check( 'D0' in labels( child ), 'the dragged label did not drop into the sheet' )
    session.check( 'D0' not in labels( root ), 'the dragged label stayed on the root sheet' )


SCENARIOS = {
    'drop_can_be_undone': drop_can_be_undone,
    'group_moves_whole': group_moves_whole,
    'member_leaves_group': member_leaves_group,
    'group_keeps_wires': group_keeps_wires,
    'undo_restores_trim': undo_restores_trim,
    'escape_undoes_increment': escape_undoes_increment,
    'delete_does_not_drop': delete_does_not_drop,
    'drag_drops_into_sheet': drag_drops_into_sheet,
}


def extra_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    # Keys for the commands the scenarios need that have none
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'sch.InteractiveMove.move\tF6\nsch.InteractiveMove.drag\tF7\nsch.Interactive.incrementPrimary\tF8\n'
                      'sch.InteractiveEdit.breakWire\tF9\n' )

    session.start_editor( 'sch', is_infobar_shown = False, project_file = 'sch_lost_work.kicad_sch' )
    SCENARIOS[arguments.scenario]( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_lost_work', extra_arguments, demo = 'sch_lost_work' ) )

#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
Component Re-route (Shift+R) after the part was rotated or flipped in the same move (#424): the left button is pressed
on R16 and held, the part is turned (Space rotates, L flips) and Shift+R hands the move to the router's footprint drag
with the part as turned, and the release drops it. Each drop must keep the orientation and the tracks must follow; one
undo must put the board back, orientation included. The way back is covered too: a second Shift+R gives the turned
part to the plain move again, and that drop must be the one a move that never left it makes.
"""

import os
import re
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_move_reroute import ALIGNED_AT, AXES_BOX, CARRIED_TO, STATUS_REGION, settle_at, toggle_reroute
from case_move_reroute_drag import BOARD_REGION, PART_POINT, PART_REGION, FIRST_STRETCH, SECOND_STRETCH, undo_and_compare


# Component Re-route lasts from one move to the next: whether the next move starts on the router's drag
REROUTE = { 'on': False }


def turned_drag( session, keys, name ):
    """
    Press on the part, drag, send `keys` (xdotool key names) to the window with the button down, drag on and release.
    The picture of the board after the release is returned. One xdotool process, as in case_move_reroute_drag.
    A move that starts on the router's drag is first given back to the plain move, so `keys` always begin in one.
    """
    session.wait_editor_quiet()

    if REROUTE['on'] and keys and keys[0] != 'shift+r':
        keys = [ 'shift+r' ] + list( keys )

    for key in keys:
        if key == 'shift+r':
            REROUTE['on'] = not REROUTE['on']

    command = [ 'xdotool', 'mousemove', str( PART_POINT[0] ), str( PART_POINT[1] ) ]
    where = [ PART_POINT ]

    def stretch( target ):
        start = where[0]

        for step in range( 1, 5 ):
            x = start[0] + ( target[0] - start[0] ) * step // 4
            y = start[1] + ( target[1] - start[1] ) * step // 4
            command.extend( [ 'mousemove', str( x ), str( y ), 'sleep', '0.25' ] )

        where[0] = target

    command.extend( [ 'sleep', '0.3', 'mousedown', '1' ] )
    stretch( FIRST_STRETCH )

    for key in keys:
        command.extend( [ 'key', '--window', str( session.window_id ), '--clearmodifiers', key, 'sleep', '2' ] )
        stretch( ( where[0][0] + 1, where[0][1] ) )
        stretch( where[0] )

    stretch( SECOND_STRETCH )
    command.extend( [ 'sleep', '0.5', 'mouseup', '1' ] )
    session.focus()
    session._run( command, timeout = 120 )
    session.wait_editor_quiet()
    session.move( 800, 500 )
    session.wait_idle( BOARD_REGION )
    return session.capture( name + '_dropped_taken', PART_REGION )


def saved_pose( session ):
    """R16's layer and orientation as the board is saved: ( 'F.Cu', 90.0 ). Orientations are in [0, 360)."""
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )

    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_pcb' ), 'r' ) as handle:
        text = handle.read()

    reference = text.index( '(property "Reference" "R16"' )
    start = text.rindex( '(footprint ', 0, reference )
    block = text[start:reference]
    layer = re.search( r'\(layer "([^"]+)"\)', block ).group( 1 )
    angle = re.search( r'\(rotate\s+(-?[0-9.]+)\)', block ).group( 1 )
    return ( layer, float( angle ) % 360.0 )


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    before = session.capture( 'before', PART_REGION )

    def select_part():
        session.click( *PART_POINT )
        session.wait_idle( BOARD_REGION )

    def differs( first, second ):
        return session.pictures_differ( first, second, fuzz = 4.0, threshold = 30 )

    # The references: the router's drag with the part as it was
    select_part()
    unturned = turned_drag( session, [ 'shift+r' ], 'unturned' )
    session.check( differs( before, unturned ), 'unturned: the router drag did not move the part' )
    undo_and_compare( session, before, 'unturned' )
    base_layer, base_angle = saved_pose( session )

    def check_restored( label ):
        pose = saved_pose( session )
        session.check( pose == ( base_layer, base_angle ), '%s: undo left R16 at %s, not %s' % ( label, pose, ( base_layer, base_angle ) ) )

    # Space turns it 90 degrees counterclockwise, which saves as plus 90; L puts it on the other side
    turns = (
        ( 'rotated', 'space', lambda pose: pose[0] == base_layer and abs( pose[1] - ( base_angle + 90.0 ) % 360.0 ) < 0.01 ),
        ( 'flipped', 'l', lambda pose: pose[0] != base_layer ),
    )

    for label, turn, is_turned in turns:
        select_part()
        plain = turned_drag( session, [ turn ], label + '_plain' )
        session.check( differs( before, plain ), label + ' plain: the drop did not move the part' )
        plain_pose = saved_pose( session )
        session.check( is_turned( plain_pose ), '%s plain: R16 saved as %s, not turned' % ( label, plain_pose ) )
        undo_and_compare( session, before, label + ' plain' )
        check_restored( label + ' plain' )

        # Turned, then Shift+R: the router carries it as it was turned, the tracks follow and the drop keeps it
        select_part()
        routed = turned_drag( session, [ turn, 'shift+r' ], label + '_routed' )
        session.check( differs( before, routed ), label + ' then Shift+R: the release did not drop the part' )
        session.check( differs( unturned, routed ), label + ' then Shift+R: the part came out as it began' )
        session.check( differs( plain, routed ), label + ' then Shift+R: the tracks did not follow the part' )
        pose = saved_pose( session )
        session.check( pose == plain_pose, '%s then Shift+R: R16 saved as %s, not as the plain %s' % ( label, pose, plain_pose ) )
        session.check_picture( label + '_routed_board', PART_REGION, fuzz = 4.0, threshold = 300 )
        undo_and_compare( session, before, label + ' then Shift+R' )
        check_restored( label + ' then Shift+R' )

        # And back: the router hands it to the plain move still turned, once
        select_part()
        turned_drag( session, [ turn, 'shift+r', 'shift+r' ], label + '_back' )
        pose = saved_pose( session )
        session.check( pose == plain_pose, '%s, Shift+R, Shift+R: R16 saved as %s, not as the plain %s' % ( label, pose, plain_pose ) )
        undo_and_compare( session, before, label + ', Shift+R, Shift+R' )
        check_restored( label + ', Shift+R, Shift+R' )

    # Ctrl+E's panel opens in the router's drag too: Axes set there line the pointer up with the pads it passes, and
    # the status bar names them
    session.key( 'Escape' )
    session.key( 'm', 'c' )
    session.click( *PART_POINT )
    session.carry( PART_POINT, CARRIED_TO )

    if not REROUTE['on']:
        toggle_reroute( session, CARRIED_TO )

    session.key( 'ctrl+e' )
    time.sleep( 1.5 )
    session.click( *AXES_BOX )
    time.sleep( 0.5 )
    session.key( 'Escape' )
    session.carry( CARRIED_TO, ( 330, 330 ) )
    session.carry( ( 330, 330 ), ALIGNED_AT )
    settle_at( session, ALIGNED_AT )
    session.check_picture( 'router_axes_status', session.region( STATUS_REGION ) )
    session.key( 'Escape' )
    session.key( 'Escape' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'move_reroute_turned' ) )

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
What the docked 3D view and the 2D canvas keep while the other is in use.

The 3D view has its own color preset: with it shown, View > 3D Viewer opens the separate viewer, which follows the
plot settings, and the docked view's solder mask keeps the color it had (it used to turn from green to maroon with the
viewer's preset).

The 2D canvas keeps its zoom and center across a resize made while the 3D view is shown: the window made smaller with
3 shown, then 2, shows what the same resize made in 2D shows, not the whole sheet fitted again.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_docked_3d import HEADS_UP_MASK, park_pointer, switch

SMALLER = ( 800, 700 )

# The 3D Viewer entry of the View menu, at the editor's default size
VIEW_MENU_3D_VIEWER = ( 141, 531 )


def solder_mask_color( session, picture ):
    """
    The most common dark, tinted pixel of the picture, which is the board's solder mask in the 3D view (the background
    is gray, and the copper, silkscreen and models are bright).
    """
    from PIL import Image

    counts = {}

    with Image.open( picture ).convert( 'RGB' ) as image:
        for red, green, blue in image.getdata():
            if max( red, green, blue ) < 120 and max( red, green, blue ) - min( red, green, blue ) >= 10:
                key = ( red // 8, green // 8, blue // 8 )
                counts[key] = counts.get( key, 0 ) + 1

    session.check( counts, 'no colored pixel in the 3D view' )
    red, green, blue = max( counts, key = counts.get )
    return ( red * 8 + 4, green * 8 + 4, blue * 8 + 4 )


def resize_window( session, size ):
    session._run( [ 'xdotool', 'windowsize', '--sync', str( session.window_id ), str( size[0] ), str( size[1] ) ] )
    harness.wait_for( lambda: abs( session.window_size( session.window_id )[0] - size[0] ) <= 2, 15,
                      'the window to take its new size' )
    session.wait_idle( None )


def resize_round( session, label, canvas, original_size, before ):
    """
    The window made smaller with the 2D canvas shown, and with 3 shown and then 2: the two must leave the 2D canvas
    the same, whether it is at its fit (which a canvas refits to a new size until someone zooms or pans) or zoomed.
    """
    resize_window( session, SMALLER )
    canvas_small = session.canvas_rectangle()
    park_pointer( session, canvas_small )
    resized_in_2d = session.capture( label + '_resized_in_2d', canvas_small )
    resize_window( session, original_size )
    park_pointer( session, canvas )
    session.wait_idle( canvas )

    switch( session, '3', canvas, before, '3D Layout Mode (%s)' % label )
    resize_window( session, SMALLER )
    session.wait_idle( canvas_small )
    park_pointer( session, canvas_small )
    in_3d = session.capture( label + '_resized_in_3d', canvas_small )
    switch( session, '2', canvas_small, in_3d, '2D Layout Mode after the resize (%s)' % label )
    park_pointer( session, canvas_small )
    after_3d = session.capture( label + '_resized_via_3d', canvas_small )
    session.check( not session.pictures_differ( resized_in_2d, after_3d, masks = [ HEADS_UP_MASK ] ),
                   '%s: a resize made while 3D was shown left the 2D canvas different from the same resize in 2D'
                   % label )
    resize_window( session, original_size )
    park_pointer( session, canvas )
    session.wait_idle( canvas )
    return resized_in_2d



def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    original_size = session.window_size( session.window_id )
    canvas = session.canvas_rectangle()
    x, y, width, height = canvas

    # Zoomed in on the 2D canvas, off the fit
    park_pointer( session, canvas )
    session.wait_idle( canvas )
    board_2d = session.capture( 'board_2d', canvas )

    # At its fit (a canvas refits to a new size until someone zooms or pans: the stock behavior)
    fitted = resize_round( session, 'fit', canvas, original_size, board_2d )
    session.move( x + width // 2, y + height // 2 )

    for _ in range( 3 ):
        session._run( [ 'xdotool', 'click', '4' ] )
        session.wait_editor_quiet()

    park_pointer( session, canvas )
    session.wait_idle( canvas )
    zoomed = session.capture( 'zoomed', canvas )
    session.check( session.pictures_differ( board_2d, zoomed ), 'the wheel did not zoom the 2D canvas' )

    # Zoomed in: the zoom and center are kept across the resize
    resized_in_2d = resize_round( session, 'zoomed', canvas, original_size, zoomed )
    session.check( session.pictures_differ( fitted, resized_in_2d, masks = [ HEADS_UP_MASK ] ),
                   'the resized zoomed picture is the fitted one: the case does not tell a kept zoom from a refit' )

    # The docked view's solder mask color, before and after View > 3D Viewer opens the separate viewer
    resize_window( session, original_size )
    canvas = session.canvas_rectangle()
    switch( session, '3', canvas, session.capture( 'two_d_again', canvas ), '3D Layout Mode for the color' )
    park_pointer( session, canvas )
    before = solder_mask_color( session, session.capture( 'mask_before', canvas ) )

    session.click( *session.position( 'pcbnew', 'menu_view' ) )
    session.wait_idle()
    session.click( *VIEW_MENU_3D_VIEWER )
    harness.wait_for( lambda: session.search_windows( '3D Viewer' ), 30, 'the 3D Viewer window' )
    viewer = session.search_windows( '3D Viewer' )[0]
    session.wait_idle( None )
    session.key( '2', window = viewer )
    harness.wait_for( lambda: not session.search_windows( '3D Viewer' ), 15, 'the 3D Viewer to be hidden' )
    park_pointer( session, canvas )
    session.wait_idle( canvas )
    after = solder_mask_color( session, session.capture( 'mask_after', canvas ) )
    print( 'the docked view\'s solder mask: %s before the separate viewer opened, %s after' % ( before, after ) )
    session.check( all( abs( a - b ) <= 12 for a, b in zip( before, after ) ),
                   'the docked view\'s solder mask changed from %s to %s when the 3D Viewer opened' % ( before, after ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'docked_3d_state' ) )

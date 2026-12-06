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
Find Similar Objects in pcbnew, beyond the first search (#265). The template is the first pad of R10 and the one row
set to Same is its Net, so a few pads match and the rest of the board is what the display mode acts on. The editor
starts with the remembered display mode set to Dim in its settings, and the dialog opens showing Dim (captured).

  - Normal, Apply, Cancel: the matches are selected and the board is drawn as it was. Its brightness is measured.
  - Dim with Create Expression on: Apply selects with the expression (the dialog shows it and the count, captured),
    Cancel keeps the dim (the board is captured).
  - Mask with Create Expression off: Apply selects with the rows and gives the same selection, which is checked by
    picture; Cancel keeps the mask. The dialog opened again shows the mode last used.
  - Shift+C clears the mask: the board is as bright as after the Normal search.
  - Normal again and Zoom Matching: Apply zooms to the matches; after the view is fitted to the whole board again, Apply in a new dialog zooms to the same
    view again, and a second Apply in the same dialog leaves it there.

The modes must not depend on hue (some users are colour blind), so they are told apart by luminance: the mean
luminance (Rec. 709) of the board's top left is measured in each mode, and Mask must be nearly black and Dim visibly faded.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Find Similar Objects'

# The first pad of R10 in pic_programmer, zoomed to fit
PAD_CLICK = ( 292, 255 )

# Inside the dialog, from its top left corner (the window is 780 by 763 under the harness)
NET_ROW = ( 60, 124 )
CREATE_EXPRESSION = ( 418, 514 )
ZOOM_MATCHING = ( 30, 480 )
DISPLAY_CHOICE = ( 120, 584 )
APPLY = ( 533, 735 )

NORMAL, MASK, DIM = 0, 1, 2

# Measured on 2026-12-04 (Mesa llvmpipe, the harness's colors): the board region's mean luminance was 0.2123 selected and
# drawn normally, 0.0983 in Dim (0.46 of that) and 0.0175 in Mask (0.08 of that). The limits leave room for rendering differences and not for a mode that stopped doing its job.
MASK_MOST = 0.15    # of the normal luminance: nearly black
DIM_LEAST = 0.25    # of the normal luminance: faded, but not gone
DIM_MOST = 0.60
MASK_BELOW_DIM = 0.6

def mean_luminance( session, region ):
    """The mean Rec. 709 luminance, 0 to 1, of a region of the screen."""
    path = os.path.join( session.work_dir, 'luminance.png' )

    with open( path, 'wb' ) as handle:
        handle.write( session.grab( region ) )

    result = session._run( [ 'convert', path, '-colorspace', 'Gray', '-format', '%[fx:mean]', 'info:' ] )
    return float( result.stdout.decode() )

def open_dialog( session ):
    """Shift+F, a click on the pad, and the dialog's window and geometry."""
    session.key( 'shift+f' )
    session.wait_idle( session.region( 'pcbnew_tool_message' ) )
    session.click( *PAD_CLICK )
    dialog = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the Find Similar Objects dialog' )
    session.wait_idle( None )
    geometry = [ entry for entry in session.mapped_windows() if entry[0] == dialog[0] ][0]
    return dialog[0], geometry

def set_net_same( session, window, geometry ):
    """Net is the one row set to Same: the pads on the template's net, three of them, match."""
    click_in( session, geometry, NET_ROW )
    session.key( 'space', window = window )
    session.wait_idle( None )

def click_in( session, geometry, point ):
    session.click( geometry[2] + point[0], geometry[3] + point[1] )
    session.wait_idle( None )

def choose_mode( session, window, geometry, mode ):
    """Open the Display choice and pick a mode with the keyboard (Home, then Down), as the popup's place depends on the choice."""
    click_in( session, geometry, DISPLAY_CHOICE )
    session.key( 'Home', window = window )

    if mode:
        session.key( *( [ 'Down' ] * mode ), window = window )

    session.key( 'Return', window = window )
    session.wait_idle( None )

def close_dialog( session, window ):
    """Cancel: Escape."""
    session.key( 'Escape', window = window )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 10, 'the dialog to close' )
    session.wait_idle( None )

def case( session, arguments ):
    session.start_editor( 'pcbnew', extra_editor = { 'find_similar': { 'display_mode': DIM } } )
    region = session.region( 'pcbnew_board_pours' )

    # The dialog starts in the mode that was remembered, Dim, and Net becomes the one row set to Same
    window, geometry = open_dialog( session )
    session.check_picture( 'dialog_remembered', geometry[2:6] )
    set_net_same( session, window, geometry )

    # Normal: the matches are selected and nothing is faded
    choose_mode( session, window, geometry, NORMAL )
    click_in( session, geometry, APPLY )
    close_dialog( session, window )
    normal = mean_luminance( session, region )
    session.check_picture( 'board_normal', region )
    session.check_picture( 'selection_normal', session.region( 'properties' ) )
    print( 'luminance, Normal: %.4f' % normal )

    # Dim with the expression: it is what selects, and it is on view
    window, geometry = open_dialog( session )
    set_net_same( session, window, geometry )
    choose_mode( session, window, geometry, DIM )
    click_in( session, geometry, CREATE_EXPRESSION )
    click_in( session, geometry, APPLY )
    session.check_picture( 'dialog_expression', geometry[2:6] )
    close_dialog( session, window )
    dim = mean_luminance( session, region )
    session.check_picture( 'board_dim', region )
    print( 'luminance, Dim: %.4f (%.3f of Normal)' % ( dim, dim / normal ) )

    # Cancel after Apply kept the dim, so the board is faded now and the selection is the same
    session.check( DIM_LEAST * normal < dim < DIM_MOST * normal,
                   'Dim is faded: %.4f against %.4f drawn normally' % ( dim, normal ) )
    selection_by_expression = session.capture( 'selection_by_expression', session.region( 'properties' ) )

    # Mask with the rows
    window, geometry = open_dialog( session )
    session.check_picture( 'dialog_remembered_again', geometry[2:6] )
    set_net_same( session, window, geometry )
    choose_mode( session, window, geometry, MASK )
    click_in( session, geometry, CREATE_EXPRESSION )
    click_in( session, geometry, APPLY )
    close_dialog( session, window )
    mask = mean_luminance( session, region )
    session.check_picture( 'board_mask', region )
    print( 'luminance, Mask: %.4f (%.3f of Normal)' % ( mask, mask / normal ) )
    session.check( mask < MASK_MOST * normal, 'Mask is nearly black: %.4f against %.4f drawn normally' % ( mask, normal ) )
    session.check( mask < MASK_BELOW_DIM * dim, 'Mask is darker than Dim: %.4f against %.4f' % ( mask, dim ) )

    selection_by_rows = session.capture( 'selection_by_rows', session.region( 'properties' ) )
    session.check( not session.pictures_differ( selection_by_expression, selection_by_rows ),
                   'the expression and the rows select the same objects' )

    # Shift+C clears the mask: as bright as after the Normal search, and the selection stays
    session.key( 'shift+c' )
    session.wait_idle( region )
    cleared = mean_luminance( session, region )
    session.check_picture( 'board_cleared', region )
    session.check( abs( cleared - normal ) < 0.01 * normal,
                   'Shift+C clears the mask: %.4f against %.4f drawn normally' % ( cleared, normal ) )

    # Zoom Matching zooms on each Apply; the canvas below the heads-up display is the picture
    zoom_region = ( 35, 215, 985, 690 )
    window, geometry = open_dialog( session )
    set_net_same( session, window, geometry )
    choose_mode( session, window, geometry, NORMAL )
    click_in( session, geometry, ZOOM_MATCHING )
    click_in( session, geometry, APPLY )
    first_zoom = session.capture( 'zoomed_first', zoom_region )
    click_in( session, geometry, APPLY )
    second_zoom = session.capture( 'zoomed_again', zoom_region )
    session.check( not session.pictures_differ( first_zoom, second_zoom ), 'a second Apply zooms to the same view' )
    close_dialog( session, window )
    session.check_picture( 'zoomed', zoom_region )

    # Zoom to fit the whole board, and a new dialog's Apply zooms back to the same view
    session.zoom_to_fit( 'pcbnew' )
    session.wait_idle( zoom_region )
    fitted = session.capture( 'fitted', zoom_region )
    session.check( session.pictures_differ( first_zoom, fitted ), 'the view was zoomed out' )

    window, geometry = open_dialog( session )
    set_net_same( session, window, geometry )
    click_in( session, geometry, APPLY )
    third_zoom = session.capture( 'zoomed_third', zoom_region )
    close_dialog( session, window )
    session.check( not session.pictures_differ( first_zoom, third_zoom ), 'each Apply zooms to the matches again' )

if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'find_similar_modes' ) )

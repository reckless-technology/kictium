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
The sub-options of Cross Select Mode and the objects it mirrors, one per run (--option). The schematic and PCB editors
run in one process with the mode on and the one option set; the op-amp U2A is selected in the schematic editor and the
PCB editor is looked at.

dimming     the board is dimmed except U2 (the red track must stand clearly lower against the background by luminance,
            measured as a WCAG contrast ratio), with no zoom
zooming     the PCB editor zooms in on U2 (the zoom readout changes, captured), with no dim
reposition  off, the PCB view stays where it was; Ctrl+Shift+Y turns it on (the settings file says so) and selecting
            U3 puts U3 in the middle of the board with the zoom as it was (captured)
focus       the PCB editor comes to the top
nets        with only Nets on, the symbol selects nothing in the PCB editor, and a click on the wire of the VPP_ON net
            selects the net's pads and tracks (captured)
pins        with only Pins on, the symbol selects nothing in the PCB editor, and a click on a pin of U2A selects its pad
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

PCB_BOARD = ( 35, 105, 985, 800 )
PCB_HUD = ( 38, 110, 400, 100 )          # the heads-up display follows the pointer
AWAY = ( 1450, 400 )                     # over the Properties panel, clear of both canvases
ZOOM_READOUT = ( 448, 976, 60, 24 )      # "Z 0.92" at the left of the status bar's coordinates

# A red track of the board as it loads, and the board's own color next to it
TRACK = ( 35 + 722, 105 + 560 )
BACKGROUND = ( 35 + 726, 105 + 560 )

# How many times more of its contrast with the background (the ratio's excess over 1:1) an object must have undimmed
# than dimmed for the dim to read by luminance alone
MINIMUM_DIM_RATIO = 3.0

# The schematic editor's positions: U3, and a pin of U2A (its non-inverting input)
SCHEMATIC_U3 = ( 487, 716 )
SCHEMATIC_PIN = ( 579, 291 )

KINDS_OFF = { 'components': False, 'nets': False, 'pins': False }


def press( session, editor, *keys ):
    """Keys for an editor: they go to its canvas, which takes the focus when the pointer is over it."""
    session.move( *session.position( editor, 'canvas_center' ) )
    session.wait_editor_quiet()
    session.key( *keys )
    session.move( *AWAY )
    session.wait_idle( None )


def click( session, editor, point ):
    session.activate( editor )
    session.click( *point )
    session.move( *AWAY )
    session.wait_idle( None )


def properties_now( session, name ):
    """
    The PCB editor's Properties panel as it is now (the PCB editor is on top), to wait for a change from. The PCB editor
    gets a selection by a message the schematic editor sends after it has handled a click, and shows it a moment later:
    nothing on the schematic editor's screen says it has arrived, so the case waits for the panel to leave this state.
    """
    return session.capture( name, session.region( 'properties' ) )


def wait_for_selection( session, before ):
    """Wait for the PCB editor's Properties panel (the PCB editor is on top) to differ from `before`."""
    session.wait_for_change( session.region( 'properties' ), before, timeout = 60 )


def properties( session, editor, name, before = None ):
    session.activate( editor )
    session.move( *AWAY )

    if before:
        wait_for_selection( session, before )

    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( name, session.region( 'properties' ) )


def contrast( session ):
    return harness.contrast_ratio( session.pixel( *TRACK ), session.pixel( *BACKGROUND ) )


def case( session, arguments ):
    cross_select = { 'enabled': True }

    if arguments.option in ( 'dimming', 'zooming' ):
        cross_select[arguments.option] = True
    elif arguments.option == 'focus':
        cross_select['focus_document'] = True
    elif arguments.option == 'nets':
        cross_select.update( KINDS_OFF, nets = True )
    elif arguments.option == 'pins':
        cross_select.update( KINDS_OFF, pins = True )

    session.launch_pair( extra_common = { 'navigation': { 'cross_select': cross_select } } )

    session.activate( 'pcbnew' )
    zoom = session.grab( ZOOM_READOUT )
    empty = properties_now( session, 'properties_empty' )
    undimmed_ratio = contrast( session )
    session.check( session.top_editor() == 'pcbnew', 'the PCB editor is not on top' )

    if arguments.option == 'nets':
        click( session, 'eeschema', session.position( 'eeschema', 'symbol_click' ) )
        properties( session, 'pcbnew', 'pcb_symbol_mirrors_nothing' )
        press( session, 'eeschema', 'Escape' )
        click( session, 'eeschema', session.position( 'eeschema', 'wire_point' ) )
        properties( session, 'pcbnew', 'pcb_net_selected', empty )
        session.check_picture( 'pcb_net_selected_board', PCB_BOARD, masks = ( PCB_HUD, ) )
        return

    if arguments.option == 'pins':
        click( session, 'eeschema', session.position( 'eeschema', 'symbol_click' ) )
        properties( session, 'pcbnew', 'pcb_symbol_mirrors_nothing' )
        press( session, 'eeschema', 'Escape' )
        click( session, 'eeschema', SCHEMATIC_PIN )
        properties( session, 'pcbnew', 'pcb_pad_selected', empty )
        return

    if arguments.option == 'reposition':
        click( session, 'eeschema', session.position( 'eeschema', 'symbol_click' ) )
        session.activate( 'pcbnew' )
        session.move( *AWAY )
        wait_for_selection( session, empty )
        session.wait_idle( None )
        session.check_picture( 'pcb_reposition_off', PCB_BOARD, masks = ( PCB_HUD, ) )
        selected_u2 = properties_now( session, 'properties_u2' )

        session.activate( 'eeschema' )
        press( session, 'eeschema', 'ctrl+shift+y' )
        harness.wait_for( lambda: session.read_common_settings()['navigation']['cross_select']['reposition'] or None,
                          15, 'Reposition to be saved on' )
        press( session, 'eeschema', 'Escape' )
        click( session, 'eeschema', SCHEMATIC_U3 )

        session.activate( 'pcbnew' )
        session.move( *AWAY )
        wait_for_selection( session, selected_u2 )
        session.wait_idle( None )
        session.check_picture( 'pcb_reposition_on', PCB_BOARD, masks = ( PCB_HUD, ) )
        session.check( session.grab( ZOOM_READOUT ) == zoom, 'Reposition changed the zoom' )
        return

    click( session, 'eeschema', session.position( 'eeschema', 'symbol_click' ) )

    if arguments.option == 'focus':
        session.check( session.top_editor() == 'pcbnew', 'the PCB editor did not come to the top' )
        properties( session, 'pcbnew', 'pcb_focused', empty )
        return

    session.check( session.top_editor() == 'eeschema', 'the schematic editor lost the top' )
    session.activate( 'pcbnew' )
    session.move( *AWAY )
    wait_for_selection( session, empty )
    session.wait_idle( None )
    properties( session, 'pcbnew', 'pcb_selected' )

    if arguments.option == 'dimming':
        session.check_picture( 'pcb_dimmed', PCB_BOARD, masks = ( PCB_HUD, ) )
        session.check( session.grab( ZOOM_READOUT ) == zoom, 'dimming alone changed the zoom' )

        dimmed_ratio = contrast( session )
        drop = ( undimmed_ratio - 1.0 ) / ( dimmed_ratio - 1.0 )
        print( 'track against background: undimmed %.2f:1, dimmed %.2f:1 (%.1f times less contrast dimmed)'
               % ( undimmed_ratio, dimmed_ratio, drop ) )
        session.check( drop >= MINIMUM_DIM_RATIO, 'the dim only lowers the track\'s contrast against the background '
                       'from %.2f to %.2f' % ( undimmed_ratio, dimmed_ratio ) )
    else:
        session.check_picture( 'pcb_zoomed', PCB_BOARD, masks = ( PCB_HUD, ) )
        session.check( session.grab( ZOOM_READOUT ) != zoom, 'zooming did not change the zoom' )


def extra_arguments( parser ):
    parser.add_argument( '--option', required = True,
                         choices = ( 'dimming', 'zooming', 'reposition', 'focus', 'nets', 'pins' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'cross_select_options', extra_arguments ) )

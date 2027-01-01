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
Cross Select Mode (Shift+Ctrl+X), with the schematic and PCB editors in one process.

Off by default: a symbol selected in the schematic editor selects nothing in the PCB editor. Shift+Ctrl+X turns it on
(the settings file says so), and the Tools menu shows no check mark in either state (the menu is captured on and off and
the two pictures are the same). With it on, a symbol selected in the schematic editor selects its footprint in the PCB
editor at once, with no zoom, no dim and no change of the editor on top, and a footprint selected in the PCB editor
selects its symbol. A footprint of the sheet the schematic editor is not showing clears its selection and the sheet
stays. An empty selection is mirrored too.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

PCB_BOARD = ( 35, 105, 985, 800 )
PCB_HUD = ( 38, 110, 400, 100 )          # the heads-up display follows the pointer
SCHEMATIC_HIERARCHY = ( 0, 66, 200, 100 )
AWAY = ( 1450, 400 )                     # over the Properties panel, clear of both canvases
ZOOM_READOUT = ( 448, 976, 60, 24 )      # "Z 0.92" at the left of the status bar's coordinates
TOOLS_MENU = ( 322, 14 )
TOOLS_MENU_REGION = ( 297, 24, 414, 430 )

# The PCB editor's positions of the footprint of the sub-sheet (the PIC 28 pins socket)
OTHER_SHEET_FOOTPRINT = ( 865, 400 )


def press( session, editor, *keys ):
    """Keys for an editor: they go to its canvas, which takes the focus when the pointer is over it."""
    session.move( *session.position( editor, 'canvas_center' ) )
    session.wait_editor_quiet()
    session.key( *keys )
    session.move( *AWAY )
    session.wait_idle( None )


def select( session, editor, name ):
    """Click an object of an editor and leave the pointer off the canvases."""
    session.activate( editor )
    session.click( *session.position( editor, name ) )
    session.move( *AWAY )
    session.wait_idle( None )


def properties( session, editor, name ):
    session.activate( editor )
    session.move( *AWAY )

    # check_picture waits for the region to stop changing and for the editor to have read the move, and goes on waiting
    # for a picture that differs, so a wait of the case's own before it only said the same a second time
    session.check_picture( name, session.region( 'properties' ) )


def is_enabled( session ):
    return session.read_common_settings().get( 'navigation', {} ).get( 'cross_select', {} ).get( 'enabled', False )


def toggle( session, editor, is_expected_on ):
    """Shift+Ctrl+X in an editor, and wait for the settings file to say what the mode has become."""
    session.activate( editor )
    press( session, editor, 'ctrl+shift+x' )
    harness.wait_for( lambda: is_enabled( session ) == is_expected_on or None, 15,
                      'Cross Select Mode to be saved %s' % ( 'on' if is_expected_on else 'off' ) )


def case( session, arguments ):
    session.launch_pair()

    # Off by default: nothing follows a selection in the schematic editor
    session.check( not is_enabled( session ), 'Cross Select Mode is not off by default' )
    session.activate( 'pcb' )
    zoom = session.grab( ZOOM_READOUT )

    select( session, 'sch', 'symbol_click' )
    properties( session, 'pcb', 'pcb_none_while_off' )

    # Shift+Ctrl+X turns it on, and the Tools menu has no check mark on or off
    toggle( session, 'sch', True )
    menus = []

    # The first time GTK opens a menu it lays it out narrower than it does afterwards, so open and close it once
    session.activate( 'sch' )
    session.open_menu( *TOOLS_MENU )
    session.wait_idle( TOOLS_MENU_REGION )
    session.key( 'Escape' )
    session.wait_idle( None )

    for state in ( 'on', 'off' ):
        session.activate( 'sch' )
        session.open_menu( *TOOLS_MENU )
        session.wait_idle( TOOLS_MENU_REGION )
        menus.append( session.capture( 'tools_menu_' + state, TOOLS_MENU_REGION ) )

        if state == 'on':
            session.check_picture( 'tools_menu', TOOLS_MENU_REGION )

        session.key( 'Escape' )
        session.wait_idle( None )

        if state == 'on':
            toggle( session, 'sch', False )

    session.check( session.compare_files( menus[0], menus[1] ) == 0, 'the Tools menu differs between on and off' )
    toggle( session, 'sch', True )

    # On: a symbol selected in the schematic editor is selected in the PCB editor at once
    session.activate( 'sch' )
    press( session, 'sch', 'Escape' )
    select( session, 'sch', 'symbol_click' )
    session.check( session.top_editor() == 'sch', 'the schematic editor lost the top to the PCB editor' )

    properties( session, 'pcb', 'pcb_selected' )
    session.check_picture( 'pcb_selected_board', PCB_BOARD, masks = ( PCB_HUD, ) )
    session.check( session.grab( ZOOM_READOUT ) == zoom, 'the PCB editor zoomed' )

    # Clearing the selection is mirrored
    session.activate( 'sch' )
    press( session, 'sch', 'Escape' )
    properties( session, 'pcb', 'pcb_cleared' )

    # And the other way: a footprint selected in the PCB editor selects its symbol
    session.activate( 'sch' )
    zoom_schematic = session.grab( ZOOM_READOUT )
    select( session, 'pcb', 'footprint_click' )
    session.check( session.top_editor() == 'pcb', 'the PCB editor lost the top to the schematic editor' )
    properties( session, 'sch', 'sch_selected' )
    session.check( session.grab( ZOOM_READOUT ) == zoom_schematic, 'the schematic editor zoomed' )

    # A footprint on the sheet that is not shown clears the selection, and the sheet stays
    session.activate( 'pcb' )
    session.click( *OTHER_SHEET_FOOTPRINT )
    session.move( *AWAY )
    session.wait_idle( None )
    properties( session, 'pcb', 'pcb_other_sheet_selected' )
    properties( session, 'sch', 'sch_cleared_other_sheet' )
    session.check_picture( 'sch_hierarchy', SCHEMATIC_HIERARCHY )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'cross_select' ) )

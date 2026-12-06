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
Cross Probe (Tools > Cross Probe, T C), both directions, with the schematic and PCB editors in one process.

From the PCB editor, T C asks "Choose Object To Navigate" and a click on the footprint U3 picks it: the pick stays in the
PCB editor (its prompt is still up and it is still the editor on top), and the schematic editor, which was not
touched, has selected the symbol, zoomed in on it and dimmed everything else (captured). Shift+C there clears the dim
and the zoom stays (captured, and the zoom readout). A right-click in the PCB editor ends the probe (its prompt goes), and
a further click selects U2 there and probes nothing: the schematic editor is as it was.

From the schematic editor the same, with "Choose Navigation Point" and the op-amp U2A: the PCB editor zooms to U2 and
dims the board. The dimmed copper is then measured against the board's background: by luminance (WCAG contrast ratio)
the dimmed track must stand clearly lower than the same track undimmed.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

SCHEMATIC_CANVAS = ( 242, 66, 1016, 870 )
PCB_BOARD = ( 35, 105, 985, 515 )
PCB_HUD = ( 38, 110, 400, 100 )          # the heads-up display follows the pointer
TOOL_MESSAGE = ( 1200, 976, 400, 24 )    # the right of the status bar, where a tool's prompt is
ZOOM_READOUT = ( 448, 976, 60, 24 )     # "Z 0.92" at the left of the status bar's coordinates
AWAY = ( 1450, 400 )                     # over the Properties panel, clear of both canvases

# How many times more of its contrast with the background (the ratio's excess over 1:1) an object must have undimmed
# than dimmed for the dim to read by luminance alone
MINIMUM_DIM_RATIO = 3.0


def press( session, editor, *keys ):
    """Keys for an editor: they go to its canvas, which takes the focus when the pointer is over it."""
    session.move( *session.position( editor, 'canvas_center' ) )
    session.wait_editor_quiet()
    session.key( *keys )
    session.move( *AWAY )
    session.wait_idle( None )


def pick( session, editor, name ):
    session.activate( editor )
    session.click( *session.position( editor, name ) )
    session.move( *AWAY )
    session.wait_idle( None )


def case( session, arguments ):
    session.launch_pair()

    # PCB editor to schematic editor, on the board as it loads
    session.activate( 'pcbnew' )
    session.click( *session.position( 'pcbnew', 'canvas_center' ) )
    press( session, 'pcbnew', 't', 'c' )
    session.wait_idle( TOOL_MESSAGE )
    session.check_picture( 'pcb_prompt', TOOL_MESSAGE )

    pick( session, 'pcbnew', 'footprint_click' )

    session.check( session.top_editor() == 'pcbnew', 'the PCB editor did not stay on top after its pick' )
    session.check_picture( 'pcb_prompt_after_pick', TOOL_MESSAGE )

    session.activate( 'eeschema' )
    session.move( *AWAY )
    session.wait_idle( None )
    session.check_picture( 'sch_probed', SCHEMATIC_CANVAS )
    session.check_picture( 'sch_probed_properties', session.region( 'properties' ) )
    zoom_after_probe = session.grab( ZOOM_READOUT )

    # Shift+C clears the dim in the editor that is dimmed, and the zoom stays
    press( session, 'eeschema', 'shift+c' )
    session.check_picture( 'sch_cleared', SCHEMATIC_CANVAS )
    session.check( session.grab( ZOOM_READOUT ) == zoom_after_probe, 'Shift+C changed the zoom' )

    # A right-click in the PCB editor ends its probe, and the next click only selects
    session.activate( 'pcbnew' )
    session.click( *session.position( 'pcbnew', 'canvas_center' ), button = 3 )
    session.wait_idle( TOOL_MESSAGE )
    session.check_picture( 'pcb_prompt_ended', TOOL_MESSAGE )
    pick( session, 'pcbnew', 'footprint_click' )

    session.activate( 'eeschema' )
    session.move( *AWAY )
    session.wait_idle( None )
    session.check_picture( 'sch_unprobed', SCHEMATIC_CANVAS )

    # Schematic editor to PCB editor: back to the loaded views first
    press( session, 'eeschema', 'v', 'd' )
    session.activate( 'pcbnew' )
    press( session, 'pcbnew', 'Escape' )
    press( session, 'pcbnew', 'shift+c' )
    press( session, 'pcbnew', 'v', 'd' )
    session.activate( 'eeschema' )
    press( session, 'eeschema', 't', 'c' )
    session.wait_idle( TOOL_MESSAGE )
    session.check_picture( 'sch_prompt', TOOL_MESSAGE )

    pick( session, 'eeschema', 'symbol_click' )
    session.check( session.top_editor() == 'eeschema', 'the schematic editor did not stay on top after its pick' )

    session.activate( 'pcbnew' )
    session.move( *AWAY )
    session.wait_idle( None )
    session.check_picture( 'pcb_probed', PCB_BOARD, masks = ( PCB_HUD, ) )

    # The dim must read by luminance, not hue: a red track and the board's background, dimmed and then undimmed by
    # Shift+C (the view is the same), as WCAG contrast ratios
    track = ( PCB_BOARD[0] + 600, PCB_BOARD[1] + 125 )
    background = ( PCB_BOARD[0] + 300, PCB_BOARD[1] + 330 )
    dimmed_ratio = harness.contrast_ratio( session.pixel( *track ), session.pixel( *background ) )

    press( session, 'pcbnew', 'shift+c' )
    undimmed_ratio = harness.contrast_ratio( session.pixel( *track ), session.pixel( *background ) )
    drop = ( undimmed_ratio - 1.0 ) / ( dimmed_ratio - 1.0 )
    print( 'track against background: undimmed %.2f:1, dimmed %.2f:1 (%.1f times less contrast dimmed)'
           % ( undimmed_ratio, dimmed_ratio, drop ) )
    session.check( drop >= MINIMUM_DIM_RATIO,
                   'the dim only lowers the track\'s contrast against the background from %.2f to %.2f'
                   % ( undimmed_ratio, dimmed_ratio ) )
    session.check_picture( 'pcb_cleared', PCB_BOARD, masks = ( PCB_HUD, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'cross_probe' ) )

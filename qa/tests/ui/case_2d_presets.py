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
#
"""
The Kictium 2D view presets: a new project under the Altium-style profile opens in Kictium Transparent 2D (pours see
through), the Appearance panel's View selector switches it to Kictium Standard 2D (pours opaque), and the board region
is captured both ways. Without pixels: the color theme in the editor's settings file, and the opacities in the
project's .kicad_prl, written when the editor closes.
"""

import json
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

TRANSPARENT_OPACITIES = { 'tracks': 0.85, 'vias': 0.8, 'pads': 0.8, 'zones': 0.25, 'shapes': 0.6 }
STANDARD_OPACITIES = { 'tracks': 1.0, 'vias': 1.0, 'pads': 1.0, 'zones': 1.0, 'shapes': 1.0 }


# A pixel inside a thick track of the demo board, as the board region shows it after zoom-to-fit. Transparent 2D draws
# the track at opacity 0.85 over the canvas background, Standard 2D opaque, so the pixel says whether the preset's
# object opacities have reached the canvas
TRACK_PIXEL = ( 60 + 291, 215 + 167 )
TRACK_COLOR_TRANSPARENT = ( 7, 7, 223 )
TRACK_COLOR_STANDARD = ( 0, 0, 255 )


def opacities( session ):
    """The board opacities stored in the project's .kicad_prl."""
    path = os.path.splitext( session.project_path )[0] + '.kicad_prl'

    with open( path, 'r' ) as handle:
        stored = json.load( handle )['board']['opacity']

    return { name: stored[name] for name in TRANSPARENT_OPACITIES }


def open_view_presets_menu( session ):
    """Open View > 2D View Presets; the submenu opens beside the entry."""
    known = session.open_menu( *session.position( 'pcb', 'menu_view' ) )
    session.wait_idle()
    # Pointed at and not clicked, as click_menu_path() does: a clicked submenu can stay closed (#1262)
    session.move( *session.position( 'pcb', 'menu_view_presets' ) )
    harness.wait_for( lambda: len( session.popup_windows( known ) ) >= 2, 60, 'the View Presets submenu to open' )
    session.wait_idle()
    session.key( 'Right', refocus = False )
    session.wait_idle()


def close_menus( session ):
    """Escape closes the submenu and then the menu."""
    session.key( 'Escape' )
    session.key( 'Escape' )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcb' )
    BOARD_REGION = session.region( 'pcb_board_pours' )

    # Compare nothing until the track is see-through: that is the preset's opacities having reached the canvas
    session.wait_for_pixel( *TRACK_PIXEL, TRACK_COLOR_TRANSPARENT, 'the track opacity to reach the canvas' )

    # The default under the profile
    session.check( session.read_editor_settings( 'pcb' )['appearance']['color_theme'] == '_builtin_kictium_transparent_2d',
                   'a new profile did not start in Kictium Transparent 2D' )
    session.check_picture( 'transparent', BOARD_REGION )

    # The View menu checks the active preset
    open_view_presets_menu( session )
    session.check_picture( 'menu_transparent', session.region( 'pcb_view_presets_menu' ) )
    close_menus( session )

    # The View selector: open its list and take the entry above the current one (the first)
    baseline = session.capture( 'before_switch', BOARD_REGION )
    session.click( *session.position( 'pcb', 'view_selector' ) )
    session.wait_idle()
    session.key( 'Up' )
    session.key( 'Return' )
    session.wait_for_change( BOARD_REGION, baseline )
    session.wait_for_pixel( *TRACK_PIXEL, TRACK_COLOR_STANDARD, 'the tracks to be drawn opaque' )
    session.check_picture( 'standard', BOARD_REGION )

    session.check( session.read_editor_settings( 'pcb' )['appearance']['color_theme'] == '_builtin_kictium_standard_2d',
                   'the settings file does not name Kictium Standard 2D after the switch' )

    # The change was made in the panel, and the menu follows it
    open_view_presets_menu( session )
    session.check_picture( 'menu_standard', session.region( 'pcb_view_presets_menu' ) )
    close_menus( session )

    # Closing the editor writes the project's local settings
    session.key( 'ctrl+shift+q' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'the editor to close' )
    session.check( opacities( session ) == STANDARD_OPACITIES,
                   'Standard 2D should store opacity 1.0 everywhere, the .kicad_prl has %s' % opacities( session ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, '2d_presets' ) )

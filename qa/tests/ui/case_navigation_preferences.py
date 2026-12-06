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
The Navigation preferences (#224, #301) in the schematic editor: T P opens Preferences, and the Navigation page is
captured with its defaults: Zooming on with its slider at Close, Dimming on at 80, Cross Selection off with the options
under it greyed and unchecked and the three objects checked. The Mouse and Touchpad page, captured, has auto pan on
and the speed slider in pixels a second. Ticking Cross Selection enables its options (captured), and OK saves them:
the settings file names the mode on, the defaults of the page and the auto pan speed of 1200 pixels a second.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Inside the Preferences dialog, from its top left corner
NAVIGATION_PAGE = ( 67, 97 )
MOUSE_PAGE = ( 67, 74 )
CROSS_SELECTION = ( 247, 342 )
CROSS_ZOOMING = ( 268, 419 )
OK_BUTTON_FROM_RIGHT = ( 60, 21 )     # the OK button, counted back from the dialog's bottom right corner


def case( session, arguments ):
    # auto pan is the shipped default, which the harness turns off for every other case
    session.start_editor( 'eeschema', extra_common = { 'input': { 'auto_pan': True } } )

    session.click( *session.position( 'eeschema', 'canvas_center' ) )
    session.key( 't', 'p' )
    dialog = session.wait_for_window( r'^Preferences' )
    session.wait_idle( None )
    x, y, width, height = session.window_geometry( dialog )

    session.click( x + MOUSE_PAGE[0], y + MOUSE_PAGE[1] )
    session.wait_idle( ( x, y, width, height ) )
    session.check_picture( 'mouse_page', ( x, y, width, height ) )

    # The Navigation page is taller than the others, and the dialog grows to hold it
    session.click( x + NAVIGATION_PAGE[0], y + NAVIGATION_PAGE[1] )
    session.wait_idle( None )
    x, y, width, height = session.window_geometry( dialog )
    region = ( x, y, width, height )
    session.check_picture( 'navigation_page', region )

    session.click( x + CROSS_SELECTION[0], y + CROSS_SELECTION[1] )
    session.click( x + CROSS_ZOOMING[0], y + CROSS_ZOOMING[1] )
    session.wait_idle( region )
    session.check_picture( 'cross_selection_on', region )

    session.click( x + width - OK_BUTTON_FROM_RIGHT[0], y + height - OK_BUTTON_FROM_RIGHT[1] )
    harness.wait_for( lambda: not session.search_windows( r'^Preferences' ), 15, 'the dialog to close' )

    settings = session.read_common_settings()
    navigation = settings['navigation']
    session.check( navigation['cross_select']['enabled'] and navigation['cross_select']['zooming'],
                   'the mode and its Zooming option are not saved on: %r' % navigation )
    session.check( not navigation['cross_select']['dimming'] and not navigation['cross_select']['reposition']
                   and not navigation['cross_select']['focus_document'], 'another option is on: %r' % navigation )
    session.check( navigation['highlight_zoom'] and navigation['highlight_zoom_level'] == 100
                   and navigation['highlight_dim'] and navigation['highlight_dim_percent'] == 80,
                   'Highlight Methods are not the defaults: %r' % navigation )
    session.check( settings['input']['auto_pan'] and settings['input']['auto_pan_speed'] == 1200,
                   'auto pan is not on at 1200 pixels a second: %r' % settings['input'] )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'navigation_preferences' ) )

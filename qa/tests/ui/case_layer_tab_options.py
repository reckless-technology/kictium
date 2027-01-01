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
The Layer Tabs options (#221): color boxes for the electrical, the mechanical and the other layers, and the current
layer's name in bold. All are on by default. Each scenario turns its option off (all_off: all four), pictures the two
ends of the tab bar, checks that the editor keeps the choice in its settings, and turns it on again, which gives the
first picture back.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import layer_tab_menu as steps

# The menu entry and the setting of each option
OPTIONS = { 'electrical': ( 'electrical_boxes', 'layer_tab_electrical_boxes' ),
            'mechanical': ( 'mechanical_boxes', 'layer_tab_mechanical_boxes' ),
            'other': ( 'other_boxes', 'layer_tab_other_boxes' ),
            'bold': ( 'bold_current', 'layer_tab_bold_current' ) }

WHEEL_UP = 4
WHEEL_DOWN = 5


def picture_ends( session, name, region ):
    """Check the start of the tab bar and then its end, scrolled there by the wheel, and scroll back."""
    middle = ( region[0] + region[2] // 2, region[1] + region[3] // 2 )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()
    session.check_picture( name, region )

    for button, is_end in ( ( WHEEL_DOWN, True ), ( WHEEL_UP, False ) ):
        session.move( *middle )
        session.wait_editor_quiet()
        session._run( [ 'xdotool', 'click', '--repeat', '30', '--delay', '150', str( button ) ] )
        session.move( *session.position( 'pcb', 'canvas_center' ) )
        session.wait_idle()

        if is_end:
            session.check_picture( name + '_end', region )


def toggle( session, options ):
    for option in options:
        steps.open_tab_menu( session )
        steps.choose_tab_option( session, OPTIONS[option][0] )


def case( session, arguments ):
    session.start_editor( 'pcb' )
    tab_bar = session.region( 'pcb_tab_bar' )
    options = list( OPTIONS ) if arguments.scenario == 'all_off' else [ arguments.scenario ]

    picture_ends( session, 'all_on', tab_bar )
    first = session.capture( 'first', tab_bar )

    toggle( session, options )
    picture_ends( session, arguments.scenario, tab_bar )

    toggle( session, options )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.wait_idle()
    session.check( not session.pictures_differ( session.capture( 'on_again', tab_bar ), first ),
                   'turning the option on again does not give the tabs back' )

    # Left off, the choices are written when the editor closes
    toggle( session, options )
    session.key( 'ctrl+shift+q' )
    harness.wait_for( lambda: session.editor.poll() is not None, 30, 'the editor to close' )
    settings = session.read_editor_settings( 'pcb' )['aui']

    for option, ( _, key ) in OPTIONS.items():
        session.check( settings[key] is ( option not in options ), 'setting %s was not kept: %r' % ( key, settings ) )


def add_arguments( parser ):
    parser.add_argument( '--scenario', choices = list( OPTIONS ) + [ 'all_off' ], required = True )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_tab_options', add_arguments ) )

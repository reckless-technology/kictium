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
F2 on a symbol: in the schematic editor under the Altium-style profile, a click on the body of op-amp U2A selects the
symbol (its value, "74HC125", is drawn inside the body, so no click can select the field). F2 opens the in-place box
over the value; a suffix and Enter change it on every unit of U2 and nothing else.

With --value hidden the value field of U2A is hidden in the scratch copy of the demo, and F2 opens no box: the status
bar says so, instead of nothing happening.
"""

import collections
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

from ui_common import in_place_editing as editing
import kicad_ui_harness as harness

# The value field of U2A, the first "74HC125" value of the demo schematic, and where its text effects end
HIDE_AFTER = '(property "Value" "74HC125"'


def hide_first_value( project_directory, file_name ):
    """Give the value field of U2A a (hide yes), in the scratch copy of the schematic."""
    path = os.path.join( project_directory, file_name )

    with open( path, 'r' ) as handle:
        text = handle.read()

    start = text.index( HIDE_AFTER )
    marker = '(justify left top)'
    insertion = text.index( marker, start ) + len( marker )
    text = text[:insertion] + '\n\t\t\t\t(hide yes)' + text[insertion:]

    with open( path, 'w' ) as handle:
        handle.write( text )


def extra_arguments( parser ):
    parser.add_argument( '--value', choices = ( 'visible', 'hidden' ), default = 'visible' )


def case( session, arguments ):
    is_hidden = arguments.value == 'hidden'

    if is_hidden:
        copy_demo = session.copy_demo

        def copy_demo_with_hidden_value():
            directory = copy_demo()
            hide_first_value( directory, 'pic_programmer.kicad_sch' )
            return directory

        session.copy_demo = copy_demo_with_hidden_value

    session.start_editor( 'sch' )
    original = editing.field_values( session.project_path )

    # Select the symbol by its body
    session.click( *session.position( 'sch', 'symbol_click' ) )
    session.wait_idle()
    session.key( 'F2' )

    if is_hidden:
        session.wait_idle()
        session.check_picture( 'status_message', session.region( 'sch_status_bar' ) )
        session.check( not session.window_title().startswith( '*' ), 'F2 on a symbol with a hidden value changed the schematic' )
        return

    # The box is over the value, inside the symbol's body
    session.wait_idle()
    session.check_picture( 'box', session.region( 'sch_symbol_value' ) )

    session.key( 'End', *editing.SUFFIX, 'Return', refocus = False )
    session.wait_title( r'^\*', 10 )

    edited_value = editing.ORIGINAL_VALUE + editing.SUFFIX
    expected = collections.Counter( original )
    expected[edited_value] = expected.pop( editing.ORIGINAL_VALUE )
    saved = editing.save_and_read( session )
    session.check( saved == expected, 'expected every "%s" to become "%s" and nothing else to change'
                   % ( editing.ORIGINAL_VALUE, edited_value ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'in_place_symbol_value', extra_arguments ) )

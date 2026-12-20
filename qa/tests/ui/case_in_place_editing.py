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
In-place editing: in the schematic editor under the Altium-style profile, select the value of U2B ("74HC125", a field
outside the symbol body), press F2, type a suffix and press Enter. The title shows the schematic modified and the saved
file has the new value (on every unit of U2, which share it) and no other change. One undo restores the value (checked
through a second save). F2 and then Esc leave the value unchanged.
"""

import collections
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common.in_place_editing import ORIGINAL_VALUE, SUFFIX, field_values, save_and_read


VALUE_REGION = ( 580, 400, 140, 60 )   # around the value of U2B, which the selection highlights


def select_value( session ):
    """Click the value of U2B and wait for its selection highlight to be drawn, so that F2 has something to edit."""
    region = VALUE_REGION
    before = session.capture( 'before_select', region )
    session.click( *session.position( 'sch', 'value_click' ) )
    session.wait_for_change( region, before )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'sch' )
    original = field_values( session.project_path )
    session.check( original[ORIGINAL_VALUE] >= 1, 'found no "%s" value in the demo schematic' % ORIGINAL_VALUE )
    edited_value = ORIGINAL_VALUE + SUFFIX

    # Select the value of U2B, edit it in place, and commit with Enter
    select_value( session )
    session.key( 'F2' )
    session.wait_idle()
    session.key( 'End', *SUFFIX, 'Return', refocus = False )
    session.wait_title( r'^\*', 10 )

    # The value belongs to the symbol, so every unit of U2 shows the new text, and no other value changes
    expected = collections.Counter( original )
    expected[edited_value] = expected.pop( ORIGINAL_VALUE )
    saved = save_and_read( session )
    session.check( saved == expected, 'expected every "%s" to become "%s" and nothing else to change, saw "%s" x%d and '
                   '"%s" x%d (from x%d)' % ( ORIGINAL_VALUE, edited_value, ORIGINAL_VALUE, saved[ORIGINAL_VALUE],
                                             edited_value, saved[edited_value], original[ORIGINAL_VALUE] ) )

    # One undo restores it
    session.key( 'ctrl+z' )
    session.wait_title( r'^\*', 10 )
    restored = save_and_read( session )
    session.check( restored == original, 'one undo did not restore the value: "%s" x%d, "%s" x%d'
                   % ( ORIGINAL_VALUE, restored[ORIGINAL_VALUE], edited_value, restored[edited_value] ) )

    # F2 then Esc leaves the value unchanged
    select_value( session )
    session.key( 'F2' )
    session.wait_idle()
    session.key( 'End', *SUFFIX, 'Escape', refocus = False )
    canceled = save_and_read( session )
    session.check( canceled == original, 'Esc did not leave the value unchanged: "%s" x%d, "%s" x%d'
                   % ( ORIGINAL_VALUE, canceled[ORIGINAL_VALUE], edited_value, canceled[edited_value] ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'in_place_editing' ) )

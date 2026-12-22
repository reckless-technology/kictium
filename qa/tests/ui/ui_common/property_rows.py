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
The rows of the Properties panel when it shows the document or a paused placement: typing into one, comparing them, and
the info bar that refuses what was typed. Points are relative to the top left of the region `properties_panel_full`.
"""

import re

import kicad_ui_harness as harness

# The whole width of the bar that comes down over the top of the canvas
INFOBAR_REGION = harness.CanvasTop( 36, 100, 984, 40 )
# In seconds; the bar goes by itself after 8
INFOBAR_TIMEOUT = 20

# A point of the canvas where the pointer is over no row
POINTER = ( 200, 640 )


def is_infobar_shown( session ):
    x, y = session.position( 'pcb', 'infobar_close' )
    return session.pixel( x - 100, y ) == session.INFOBAR_COLOR


def wait_for_infobar( session, is_shown ):
    harness.wait_for( lambda: is_infobar_shown( session ) == is_shown, INFOBAR_TIMEOUT,
                      'the info bar to %s' % ( 'come' if is_shown else 'go' ) )


def click_row( session, point ):
    left, top = session.region( 'properties_panel_full' )[:2]
    session.click( left + point[0], top + point[1] )
    session.wait_input_handled()


def type_value( session, point, *keys ):
    """Click a row's value, type over it and press Enter. The keys go to its editor, which a refocus would close."""
    click_row( session, point )
    session.key( 'ctrl+a', *keys, 'Return', refocus = False )
    session.wait_input_handled()


def capture_rows( session, name, heading, rows ):
    """A picture of rows of the panel, with a group's heading selected so that no row has its editor open."""
    click_row( session, heading )
    session.move( *POINTER )
    left, top = session.region( 'properties_panel_full' )[:2]
    return session.capture( name, ( left + rows[0], top + rows[1] ) + tuple( rows[2:] ) )


def saved_values( session, pattern ):
    """Save the change just made to the board, and return what the pattern finds in its file."""
    session.wait_title( r'^\*' )
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 60 )

    with open( session.project_path, encoding = 'utf-8' ) as handle:
        return re.findall( pattern, handle.read() )

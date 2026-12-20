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
Opening the symbol editor from the schematic, and where things are in its 1600 x 1000 window.
"""

MENUS = { 'file': ( 19, 14 ), 'edit': ( 59, 14 ), 'view': ( 103, 14 ), 'project': ( 157, 14 ), 'place': ( 213, 14 ),
          'tools': ( 262, 14 ), 'reports': ( 320, 14 ), 'window': ( 388, 14 ), 'help': ( 446, 14 ) }

# A menu hangs from its title: its entries are captured from the bar down
MENU_REGION = ( 120, 28, 520, 440 )

# The top toolbar, which holds the unit list
TOOLBAR = ( 0, 28, 1600, 44 )


def open_symbol_editor( session ):
    """Start the schematic editor, open U2A's library symbol in the symbol editor, and make its window the case's."""
    session.start_editor( 'sch' )
    session.click( *session.position( 'sch', 'symbol_click' ) )
    session.wait_idle()
    session.key( 'ctrl+shift+e' )

    window = session.wait_for_window( r'Symbol Editor', 90 )
    session._run( [ 'xdotool', 'windowsize', str( window ), '1600', '1000' ] )
    session._run( [ 'xdotool', 'windowmove', str( window ), '0', '0' ] )
    session.schematic_window = session.window_id
    session.window_id = window
    session.raise_window( window )
    session.wait_idle()


# The library tree and the SCH Library panel share the left column of the 1600 x 1000 window, under the toolbar and
# down to the message panel, which describes the symbol on the canvas rather than the panel and so is left out
LEFT_COLUMN = ( 0, 72, 262, 865 )

# The left column's width in the 1600 x 1000 window: the Editor pane is right of it, under the canvas
LEFT_COLUMN_WIDTH = 262

# How much of the pane the pictures hold from its top edge: its caption, the list, the buttons under it and the preview,
# short of its full height so the message panel under it (zoom, pointer and hint readouts) is never in the picture
PANE_PICTURE_HEIGHT = 194

# Where the pointer waits, off the canvas so its crosshair is not in the picture
POINTER_REST = ( 1590, 40 )


def bottom_under_canvas( session ):
    """The Editor pane under the canvas, right of the left column, without the message panel under it."""
    canvas_x, canvas_y, canvas_width, canvas_height = session.canvas_rectangle()
    window_width, window_height = session.window_size( session.window_id )
    top = canvas_y + canvas_height

    return ( LEFT_COLUMN_WIDTH, top, window_width - LEFT_COLUMN_WIDTH, min( PANE_PICTURE_HEIGHT, window_height - top ) )

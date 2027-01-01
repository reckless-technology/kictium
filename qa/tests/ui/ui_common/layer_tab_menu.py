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
Shared steps of the layer tab menu cases (#221, #220): open the right-click menu of a layer tab, walk it with the
keyboard and find its window.
"""

import kicad_ui_harness as harness

# The entries of the menu, in the order Altium Designer 21.7.2 lists them (capture round 5), each reached by this many
# presses of Down from the top. Separators are skipped by the keyboard.
MENU_ENTRIES = [ 'hide', 'highlight', 'hide_layers', 'show_layers', 'layer_stack_manager', 'configure_drill_symbols',
                 'layer_drawing_order', 'layer_tab_options', 'short_names', 'medium_names', 'long_names',
                 'layer_numbers', 'flipped' ]


def open_tab_menu( session, tab = 'front_copper_tab' ):
    """Right-click a layer tab and return the geometry of the popup menu's window."""
    before = { window[0] for window in session.mapped_windows() }
    session.click( *session.position( 'pcb', tab ), button = 3 )

    def menu_windows():
        return [ window for window in session.mapped_windows()
                 if window[0] not in before and window[4] > 100 and window[5] > 100 ]

    popup = harness.wait_for( menu_windows, 10, 'the layer tab menu window' )
    session.wait_idle()
    return popup[0]


def menu_region( popup ):
    """The region that holds the menu and a submenu opened beside it"""
    return ( popup[2] - 4, popup[3] - 4, popup[4] + 330, popup[5] + 8 )


def choose( session, entry ):
    """With the menu open, walk down to an entry with the keyboard and press Return."""
    walk_to( session, entry )
    session.key( 'Return' )
    session.wait_idle()


# The entries of the Layer Tabs options submenu, reached by this many presses of Down from its first one
TAB_OPTIONS = [ 'show_tab_bar', 'electrical_boxes', 'mechanical_boxes', 'other_boxes', 'bold_current' ]


def choose_tab_option( session, option ):
    """With the menu open, choose an entry of its Layer Tabs options submenu with the keyboard."""
    walk_to( session, 'layer_tab_options' )
    session.key( 'Right' )
    presses = TAB_OPTIONS.index( option )

    if presses:
        session.key( *( [ 'Down' ] * presses ) )

    session.key( 'Return' )
    session.wait_idle()


def walk_to( session, entry ):
    """Select an entry: Home picks the first one of the menu, then Down once for each entry before it."""
    session.key( 'Home' )
    presses = MENU_ENTRIES.index( entry )

    if presses:
        session.key( *( [ 'Down' ] * presses ) )


def close_menu( session ):
    session.key( 'Escape' )
    session.wait_idle()

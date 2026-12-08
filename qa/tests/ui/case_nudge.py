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
Nudge: in the schematic editor under the Altium-style profile, select a symbol and press Ctrl+Right. The Properties
panel shows the position moved one grid step (50 mils), and the saved file has exactly one symbol changed, by 1.27 mm in
X.
"""

import collections
import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


SYMBOL_PATTERN = re.compile( r'\(symbol\s+\(lib_id\s+"([^"]+)"\)\s+\(at\s+(-?[\d.]+)\s+(-?[\d.]+)\s+(-?[\d.]+)\)' )


def placed_symbols( path ):
    """The placed symbols of a schematic file as a count of ( library id, x, y, angle )."""
    with open( path, 'r' ) as handle:
        return collections.Counter( ( lib_id, float( x ), float( y ), float( angle ) )
                                    for lib_id, x, y, angle in SYMBOL_PATTERN.findall( handle.read() ) )


def case( session, arguments ):
    session.start_editor( 'sch' )
    original = placed_symbols( session.project_path )
    session.check( original, 'found no placed symbols in the demo schematic' )

    properties_region = session.region( 'properties' )

    # the body of U2A, the first 74HC125 buffer, at the fixed zoom
    session.click( *session.position( 'sch', 'symbol_click' ) )
    session.check_picture( 'selected', properties_region )

    session.key( 'ctrl+Right' )
    session.wait_title( r'^\*', 10 )
    session.check_picture( 'nudged', properties_region )

    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )
    saved = placed_symbols( session.project_path )

    removed = original - saved
    added = saved - original
    session.check( sum( removed.values() ) == 1 and sum( added.values() ) == 1,
                   'expected one symbol to move, saw %d removed and %d added' % ( sum( removed.values() ),
                                                                                  sum( added.values() ) ) )

    ( lib_id, x, y, angle ), = removed
    ( new_lib_id, new_x, new_y, new_angle ), = added
    session.check( lib_id == new_lib_id and new_y == y and new_angle == angle and abs( new_x - x - 1.27 ) < 0.001,
                   'the symbol moved from (%s, %s) to (%s, %s), not one 1.27 mm step in X' % ( x, y, new_x, new_y ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'nudge' ) )

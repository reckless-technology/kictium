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
Reading a saved schematic's value fields, for the in-place editing cases.
"""

import collections
import re

VALUE_PATTERN = re.compile( r'\(property\s+"Value"\s+"([^"]*)"' )
ORIGINAL_VALUE = '74HC125'
SUFFIX = 'ABC'


def field_values( path ):
    """The value fields of a schematic file (placed symbols and library symbols) as a count of the texts."""
    with open( path, 'r' ) as handle:
        return collections.Counter( VALUE_PATTERN.findall( handle.read() ) )


def save_and_read( session ):
    """Press Ctrl+S, wait for the file to settle (the title cannot say, an undo leaves the flag set), and read it."""
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 20 )
    return field_values( session.project_path )

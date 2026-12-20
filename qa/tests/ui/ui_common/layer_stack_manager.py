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
The Layer Stack Manager's tab, driven in its own coordinates.
"""

ADD = ( 51, 63 )

GRID_FIRST_ROW_Y = 131
GRID_ROW_HEIGHT = 31

NAME_X = 90


class Manager:
    """The open tab: clicks and pictures in the panel's own coordinates."""

    def __init__( self, session, content ):
        self.session = session
        self.geometry = content
        session.wait_idle( content )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def row( self, number ):
        return GRID_FIRST_ROW_Y + ( number - 1 ) * GRID_ROW_HEIGHT

    def picture( self, name ):
        # The pointer rests on blank ground, so no tool tip or hover is in the picture
        self.session.move( *self.point( 300, -20 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )

    def pixel( self, x, y ):
        return self.session.pixel( *self.point( x, y ) )

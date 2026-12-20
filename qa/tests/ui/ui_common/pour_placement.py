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
Where things are while a polygon pour is placed on the demo board zoomed to fit, for the pour
placement cases.
"""

# the board, and the corners of the pour, on the demo board zoomed to fit
BOARD_REGION = ( 36, 205, 984, 600 )
CORNERS = ( ( 300, 300 ), ( 600, 300 ), ( 600, 500 ), ( 300, 500 ) )
# where the pointer rests while the symbol is looked at, and the bands of its snap guides, masked from comparisons
POINTER = ( 200, 640 )
POINTER_MASKS = ( ( 0, 425, 984, 30 ), ( 150, 0, 30, 600 ) )
# a point in the Layer row's value, relative to the panel's top left: right of the label column, which is as wide as
# the longest label shown
LAYER_VALUE = ( 480, 110 )
# its drop-down arrow
LAYER_ARROW = ( 529, 110 )

# the heads-up display, at the board picture's top left
HUD_MASK = ( 0, 0, 400, 130 )

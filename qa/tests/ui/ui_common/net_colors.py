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
Points of the net color cases on the zoomed-to-fit test board in the 1600 x 1000 window: the net SIG's
track and another net's, the color the project gives SIG, and the selection filter's Tracks check
box.
"""

# Points on the zoomed-to-fit test board in the 1600x1000 window
SIG_TRACK = ( 350, 386 )      # on the long horizontal track of SIG
OTHER_TRACK = ( 350, 621 )    # on the track of OTHER

# The color the project gives SIG. The theme draws tracks a little transparent, so a pixel is compared by luminance.
NET_COLOR = ( 255, 255, 255 )

TRACKS_CHECK_BOX = ( 1070, 825 )    # "Tracks" in the selection filter, a control that takes the focus on every platform

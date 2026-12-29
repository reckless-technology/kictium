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
Starting a routing tool by its key sequence, and a short route on the demo board, for the routing cases.
"""

# The left pad of C2 (a through-hole pad, so any layer starts there), and the points in the free band below C2 that the
# route goes through: a click at the first fixes the first segment, so that the route has left its start pad (a layer
# change at the pad itself needs no via), a via is at the second and the route ends at the third
START_PAD = ( 119, 504 )
FIRST_POINT = ( 150, 535 )
VIA_POINT = ( 200, 535 )
END_POINT = ( 245, 535 )


def start_tool( session, keys ):
    """Start a routing tool by its key sequence, waiting for the tool's prompt."""
    session.wait_idle()
    idle = session.capture( 'idle', session.region( 'pcb_tool_message' ) )
    session.key( *keys )
    session.wait_for_change( session.region( 'pcb_tool_message' ), idle )
    session.wait_idle()

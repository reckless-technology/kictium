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
"""Input while items are on the pointer, when the harness's own calls would wait for an editor that does not settle."""

import time

import kicad_ui_harness as harness


def send( session, *arguments ):
    """
    Send input without waiting for the editor to settle, which it does not while items are on the pointer, then give it
    time to take it.
    """
    session._run( ['xdotool'] + list( arguments ) )
    time.sleep( 2 * harness.TIME_SCALE )

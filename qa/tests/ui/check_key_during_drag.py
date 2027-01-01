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
A key pressed while a mouse button is held leaves the button held (#1189). xdotool's --clearmodifiers, which key()
passes otherwise, releases a held button (and with --window presses it again), which ends the drag the key was meant to
arrive during. Neither key() nor any case may pass it while a button is down: this checks key() on a display of its own.
"""

import ctypes
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def main():
    directory = os.path.dirname( os.path.abspath( __file__ ) )

    try:
        with harness.UiSession( 'key_during_drag', directory, directory, output_dir = os.getcwd() ) as session:
            # A server resets when its last client leaves, and forgets the held button: stay connected
            x11 = ctypes.CDLL( 'libX11.so.6' )
            x11.XOpenDisplay.restype = ctypes.c_void_p
            x11.XCloseDisplay.argtypes = [ ctypes.c_void_p ]
            client = x11.XOpenDisplay( session.display.encode() )

            try:
                session.move( 200, 200 )
                assert not session.is_button_held(), 'a button is held before any press'

                for button in ( 1, 2, 3 ):
                    session._run( [ 'xdotool', 'mousedown', str( button ) ] )
                    session.key( 'a', 'Escape', refocus = False )
                    assert session.is_button_held(), 'key() released button %d' % button
                    session._run( [ 'xdotool', 'mouseup', str( button ) ] )
                    assert not session.is_button_held(), 'button %d is still held after its release' % button
            finally:
                x11.XCloseDisplay( client )
    except harness.Skip as skip:
        print( 'SKIP: %s' % skip )
        return 77

    print( 'a held button stays held through key()' )
    return 0


if __name__ == '__main__':
    sys.exit( main() )

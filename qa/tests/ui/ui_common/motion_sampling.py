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
How fast the editor keeps up with the pointer: moves sent straight to the X server, the motions the
editor's trace says it handled, the delay of each move, and the load on the machine meanwhile.
"""

import ctypes
import re
import time

import kicad_ui_harness as harness

class Pointer:
    """
    Pointer moves sent straight to the X server (XTest), each stamped with the monotonic clock the editor's trace uses,
    with no program started per move.
    """

    def __init__( self, display ):
        try:
            self.x11 = ctypes.CDLL( 'libX11.so.6' )
            self.xtst = ctypes.CDLL( 'libXtst.so.6' )
        except OSError as error:
            raise harness.Skip( 'libX11 or libXtst cannot be loaded: %s' % error )

        self.x11.XOpenDisplay.restype = ctypes.c_void_p
        self.x11.XOpenDisplay.argtypes = [ ctypes.c_char_p ]
        self.x11.XFlush.argtypes = [ ctypes.c_void_p ]
        self.x11.XCloseDisplay.argtypes = [ ctypes.c_void_p ]
        self.x11.XStringToKeysym.restype = ctypes.c_ulong
        self.x11.XStringToKeysym.argtypes = [ ctypes.c_char_p ]
        self.x11.XKeysymToKeycode.restype = ctypes.c_ubyte
        self.x11.XKeysymToKeycode.argtypes = [ ctypes.c_void_p, ctypes.c_ulong ]
        self.xtst.XTestFakeMotionEvent.argtypes = [ ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                                    ctypes.c_ulong ]
        self.xtst.XTestFakeButtonEvent.argtypes = [ ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong ]
        self.xtst.XTestFakeKeyEvent.argtypes = [ ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong ]

        self.connection = self.x11.XOpenDisplay( display.encode() )

        if not self.connection:
            raise harness.CaseFailure( 'cannot open the display %s' % display )

    def move( self, x, y ):
        """Move the pointer and return when the move was sent, in monotonic nanoseconds."""
        sent = time.monotonic_ns()
        self.xtst.XTestFakeMotionEvent( self.connection, -1, x, y, 0 )
        self.x11.XFlush( self.connection )
        return sent

    def click( self, button = 1 ):
        """Press and release a button where the pointer is; return when it was sent, in monotonic nanoseconds."""
        sent = time.monotonic_ns()
        self.xtst.XTestFakeButtonEvent( self.connection, button, 1, 0 )
        self.xtst.XTestFakeButtonEvent( self.connection, button, 0, 0 )
        self.x11.XFlush( self.connection )
        return sent

    def press( self, button = 1 ):
        """Press a button and hold it; return when it was sent, in monotonic nanoseconds."""
        sent = time.monotonic_ns()
        self.xtst.XTestFakeButtonEvent( self.connection, button, 1, 0 )
        self.x11.XFlush( self.connection )
        return sent

    def release( self, button = 1 ):
        """Release a held button; return when it was sent, in monotonic nanoseconds."""
        sent = time.monotonic_ns()
        self.xtst.XTestFakeButtonEvent( self.connection, button, 0, 0 )
        self.x11.XFlush( self.connection )
        return sent

    def chord( self, *names ):
        """
        Press the keys (X keysym names: 'Control_L', 'z') in order and release them in reverse, as a person types
        Ctrl+Z; return when they were sent, in monotonic nanoseconds.
        """
        codes = [ self.x11.XKeysymToKeycode( self.connection, self.x11.XStringToKeysym( name.encode() ) )
                  for name in names ]
        sent = time.monotonic_ns()

        for code in codes:
            self.xtst.XTestFakeKeyEvent( self.connection, code, 1, 0 )

        for code in reversed( codes ):
            self.xtst.XTestFakeKeyEvent( self.connection, code, 0, 0 )

        self.x11.XFlush( self.connection )
        return sent

    def close( self ):
        self.x11.XCloseDisplay( self.connection )


def handled_motions( text ):
    """Every motion the editor handled, as ( time, x, y ) in the order it handled them."""
    return [ ( int( t ), int( x ), int( y ) ) for t, x, y in re.findall( r'input-motion (\d+) (-?\d+) (-?\d+)', text ) ]


def delays( moves, handled ):
    """
    How long each move waited, in milliseconds: from when it was sent to when the editor handled it or, since the
    toolkit folds moves that queue up into the last, a later one. None for a move the editor never got to.
    """
    index = { ( x, y ): number for number, ( _, x, y ) in enumerate( moves ) }
    waits = []

    for number, ( sent, _, _ ) in enumerate( moves ):
        wait = None

        for at, x, y in handled:
            if at >= sent and index.get( ( x, y ), -1 ) >= number:
                wait = ( at - sent ) / 1e6
                break

        waits.append( wait )

    return waits


def summary( waits ):
    known = sorted( wait for wait in waits if wait is not None )

    if not known:
        return 'no moves'

    def percentile( fraction ):
        return known[ min( len( known ) - 1, int( fraction * len( known ) ) ) ]

    return 'n=%d median %.1f ms, 95th %.1f ms, worst %.1f ms' % ( len( known ), percentile( 0.5 ), percentile( 0.95 ),
                                                                 known[-1] )


def load_average():
    """
    The load averages and, where the kernel keeps it, the share of the last ten seconds that some task waited for a
    processor (pressure stall information), so that a printed figure says how busy the machine was; nothing judges it.
    """
    with open( '/proc/loadavg', 'r' ) as handle:
        text = ' '.join( handle.read().split()[:3] )

    try:
        with open( '/proc/pressure/cpu', 'r' ) as handle:
            text += ', cpu pressure %s' % handle.readline().split()[1].replace( 'avg10=', '' )
    except ( OSError, IndexError ):
        pass

    return text

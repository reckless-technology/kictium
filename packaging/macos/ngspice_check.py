#!/usr/bin/env python3
#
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
#
"""
Runs a simulation in the application's own ngspice: every code model is loaded, and a gain block of the analog code
model turns 1 V into 2.5 V.

Usage: ngspice_check.py <libngspice.dylib> <directory of the code models>
"""

import ctypes
import glob
import os
import sys

CIRCUIT = ( 'a gain block', 'v1 in 0 dc 1', 'a1 in out g1', '.model g1 gain(gain=2.5)', 'r1 out 0 1k', '.end' )

output = []


@ctypes.CFUNCTYPE( ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_void_p )
def collect( line, identifier, user ):
    output.append( line.decode( errors = 'replace' ) )
    return 0


@ctypes.CFUNCTYPE( ctypes.c_int, ctypes.c_int, ctypes.c_bool, ctypes.c_bool, ctypes.c_int, ctypes.c_void_p )
def leave( status, immediately, on_quit, identifier, user ):
    output.append( 'ngspice asked to leave with status %d' % status )
    return 0


def main():
    library, models = sys.argv[ 1:3 ]
    ngspice = ctypes.CDLL( library )
    ngspice.ngSpice_Init( collect, collect, leave, None, None, None, None )
    found = sorted( glob.glob( os.path.join( models, '*.cm' ) ) )

    for model in found:
        ngspice.ngSpice_Command( ( 'codemodel %s' % model ).encode() )

    lines = ( ctypes.c_char_p * ( len( CIRCUIT ) + 1 ) )( *[ line.encode() for line in CIRCUIT ], None )
    ngspice.ngSpice_Circ( lines )

    for command in ( 'op', 'print v(out)' ):
        ngspice.ngSpice_Command( command.encode() )

    print( '\n'.join( output ) )
    good = any( 'v(out) = 2.500000e+00' in line for line in output )
    failed = [ line for line in output if 'rror' in line ]
    print( '%d code models, %s' % ( len( found ), 'v(out) is 2.5 V' if good else 'v(out) is not 2.5 V' ) )
    return 0 if found and good and not failed else 1


if __name__ == '__main__':
    sys.exit( main() )

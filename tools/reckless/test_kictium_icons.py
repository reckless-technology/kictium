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
Test that the committed Kictium icons are complete and well formed, so a build needs no Inkscape.

It reads resources/kictium/ as tools/reckless/kictium_icons.py writes it, for the project manager and every editor: every
PNG size is present and has the size in its name, the .ico holds the six Windows sizes, the .icns holds well-formed
entries, and the full and small-size art exist.

Usage: test_kictium_icons.py [--source <kicad source tree>]
"""

import argparse
import struct
import sys
from pathlib import Path

SIZES = [ 16, 24, 32, 48, 64, 128, 256, 512 ]
ICO_SIZES = [ 16, 24, 32, 48, 64, 256 ]
IDENTIFIERS = [ 'kicad', 'sch', 'libedit', 'pcb', 'modedit', 'gbr', 'calc', 'dws', 'fp', '3d', 'pcm' ]
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


def png_size( data ):
    assert data[:8] == PNG_SIGNATURE, 'not a PNG'
    return struct.unpack( '>II', data[16:24] )


def check_program( kictium, identifier, problems ):
    for size in SIZES:
        path = kictium / 'png' / f'kictium-{identifier}-{size}.png'
        if not path.is_file():
            problems.append( f'missing {path.name}' )
        elif png_size( path.read_bytes() ) != ( size, size ):
            problems.append( f'{path.name} is not {size} x {size}' )

    ico_name = f'kictium-{identifier}.ico'
    ico = ( kictium / 'windows' / ico_name ).read_bytes()
    reserved, kind, count = struct.unpack( '<HHH', ico[:6] )
    if ( reserved, kind ) != ( 0, 1 ) or count != len( ICO_SIZES ):
        problems.append( f'{ico_name} has the wrong header or entry count' )
    else:
        found = []
        for index in range( count ):
            width, _, _, _, _, _, length, offset = struct.unpack( '<BBBBHHII', ico[6 + 16 * index:22 + 16 * index] )
            found.append( png_size( ico[offset:offset + length] )[0] )
            if ( width or 256 ) != found[-1]:
                problems.append( f'a {ico_name} directory entry disagrees with its image' )
        if sorted( found ) != ICO_SIZES:
            problems.append( f'{ico_name} holds {sorted( found )}, not {ICO_SIZES}' )

    icns_name = f'kictium-{identifier}.icns'
    icns = ( kictium / 'macos' / icns_name ).read_bytes()
    if icns[:4] != b'icns' or struct.unpack( '>I', icns[4:8] )[0] != len( icns ):
        problems.append( f'{icns_name} has a bad header or length' )
    else:
        position, codes = 8, []
        while position < len( icns ):
            code, length = icns[position:position + 4], struct.unpack( '>I', icns[position + 4:position + 8] )[0]
            png_size( icns[position + 8:position + length] )
            codes.append( code.decode() )
            position += length
        for needed in ( 'ic07', 'ic08', 'ic09', 'ic10' ):
            if needed not in codes:
                problems.append( f'{icns_name} lacks {needed}' )

    # The project manager's art is the master and kictium-small.svg; every other program has a variant of each.
    names = [ 'kictium-small.svg' ] if identifier == 'kicad' else [ f'variants/kictium-{identifier}.svg',
                                                                      f'variants/kictium-{identifier}-small.svg' ]
    for name in names:
        if not ( kictium / name ).is_file():
            problems.append( f'{name} is missing' )


FILE_TYPES = [ 'project', 'schematic', 'pcb', 'symbol', 'footprint', 'drawing-sheet', 'design-rules', 'project-settings',
               'gerber', 'gerber-job', 'drill' ]
FILE_ICON_SIZES = [ 16, 32, 48, 128 ]


def check_file_type( files, identifier, problems ):
    """One file-type icon: the art, the four PNGs, and the .ico and .icns the Windows and macOS builds name."""
    for form in ( '', '-small', '-16' ):
        if not ( files / 'svg' / f'kictium-file-{identifier}{form}.svg' ).is_file():
            problems.append( f'svg/kictium-file-{identifier}{form}.svg is missing' )

    for size in FILE_ICON_SIZES:
        path = files / 'png' / f'kictium-file-{identifier}-{size}.png'
        if not path.is_file() or png_size( path.read_bytes() ) != ( size, size ):
            problems.append( f'{path.name} is missing or is not {size} x {size}' )

    ico = ( files / 'windows' / f'kictium-file-{identifier}.ico' ).read_bytes()
    count = struct.unpack( '<HHH', ico[:6] )[2]
    found = [ png_size( ico[offset:offset + length] )[0] for length, offset in
              ( struct.unpack( '<II', ico[6 + 16 * index + 8:6 + 16 * index + 16] ) for index in range( count ) ) ]
    if sorted( found ) != ICO_SIZES:
        problems.append( f'kictium-file-{identifier}.ico holds {sorted( found )}, not {ICO_SIZES}' )

    icns = ( files / 'macos' / f'kictium-file-{identifier}.icns' ).read_bytes()
    if icns[:4] != b'icns' or struct.unpack( '>I', icns[4:8] )[0] != len( icns ):
        problems.append( f'kictium-file-{identifier}.icns has a bad header or length' )
    else:
        position, codes = 8, []
        while position < len( icns ):
            code, length = icns[position:position + 4], struct.unpack( '>I', icns[position + 4:position + 8] )[0]
            png_size( icns[position + 8:position + length] )
            codes.append( code.decode() )
            position += length
        if 'ic10' not in codes or 'ic07' not in codes:
            problems.append( f'kictium-file-{identifier}.icns lacks ic07 or ic10' )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument( '--source', type = Path, default = Path( __file__ ).resolve().parents[2] )
    kictium = parser.parse_args().source / 'resources' / 'kictium'
    problems = []

    if png_size( ( kictium / 'png' / 'kictium-splash.png' ).read_bytes() ) != ( 620, 300 ):
        problems.append( 'kictium-splash.png is not 620 x 300' )

    for identifier in IDENTIFIERS:
        check_program( kictium, identifier, problems )

    for identifier in FILE_TYPES:
        check_file_type( kictium / 'files', identifier, problems )

    for problem in problems:
        print( 'FAIL:', problem )
    if not problems:
        print( f'The Kictium icons of all {len( IDENTIFIERS )} programs are complete.' )
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit( main() )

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
Every Mach-O under the given directories runs on the oldest macOS Kictium claims and needs nothing but itself and the
system: fails on a minimum version above --maximum, and on a library that is neither the system's nor under one of the
directories.  The libraries Homebrew installs are built for the macOS of the machine, so one of them fails both ways.
Nor may an image name a directory outside them to look in (an absolute rpath): the loader would take a library from
there on the machine that built it, and find none on another.

    check_macho.py --maximum 15.0 [--relocatable] [--exclude <directory>] <directory or file>...

Needs Xcode's vtool and otool.
"""

import argparse
import os
import re
import struct
import subprocess
import sys

# Thin (32 and 64-bit) and universal images, as the first four bytes of a file read big-endian
MACHO_MAGICS = { 0xfeedface, 0xfeedfacf, 0xcefaedfe, 0xcffaedfe, 0xcafebabe, 0xcafebabf }
ARCHIVE_MAGIC = b'!<arch>\n'
SYSTEM_PREFIXES = ( '/usr/lib/', '/System/Library/' )
RELATIVE_PREFIXES = ( '@rpath/', '@loader_path/', '@executable_path/' )


def kind_of( path ):
    """'image', 'archive' or None."""
    with open( path, 'rb' ) as handle:
        start = handle.read( 8 )

    if start == ARCHIVE_MAGIC:
        return 'archive'

    # A Java class file starts like a universal image, and goes on with a version no image has architectures of
    if len( start ) < 8 or struct.unpack( '>I', start[ :4 ] )[ 0 ] not in MACHO_MAGICS:
        return None

    if start[ :4 ] in ( b'\xca\xfe\xba\xbe', b'\xca\xfe\xba\xbf' ) and struct.unpack( '>I', start[ 4: ] )[ 0 ] > 30:
        return None

    return 'image'


def version( text ):
    return tuple( int( part ) for part in ( text.split( '.' ) + [ '0', '0' ] )[ :3 ] )


def minimum_versions( output ):
    """The minimum macOS versions in the output of `vtool -show-build` or `otool -l`."""
    found = []
    command = None

    for line in output.splitlines():
        words = line.split()

        if len( words ) < 2:
            continue

        if words[ 0 ] == 'cmd':
            command = words[ 1 ]
        elif words[ 0 ] == 'minos' and command == 'LC_BUILD_VERSION':
            found.append( words[ 1 ] )
        elif words[ 0 ] == 'version' and command == 'LC_VERSION_MIN_MACOSX':
            found.append( words[ 1 ] )

    return found


def linked_libraries( output ):
    """The libraries named in the output of `otool -L`, whose own lines are the indented ones."""
    return [ match.group( 1 ) for match in
             ( re.match( r'^\s+(.+) \(compatibility version ', line ) for line in output.splitlines() ) if match ]


def rpaths( output ):
    """The rpaths in the output of `otool -l`."""
    found = []
    command = None

    for line in output.splitlines():
        words = line.split()

        if len( words ) < 2:
            continue

        if words[ 0 ] == 'cmd':
            command = words[ 1 ]
        elif words[ 0 ] == 'path' and command == 'LC_RPATH':
            found.append( line.split( None, 1 )[ 1 ].rsplit( ' (offset ', 1 )[ 0 ] )

    return found


def files_under( roots, excluded = () ):
    for root in roots:
        if os.path.isfile( root ):
            yield root
            continue

        for directory, subdirectories, names in os.walk( root ):
            subdirectories[ : ] = [ name for name in subdirectories
                                    if os.path.join( directory, name ) not in excluded ]

            for name in sorted( names ):
                path = os.path.join( directory, name )

                if not os.path.islink( path ):
                    yield path


# Where the programs of a bundle or of a prefix are: what they name to look in also holds for what they load
PROGRAM_DIRECTORIES = ( 'MacOS', 'bin' )


def is_found( library, path, searched, programs ):
    """
    True when the loader finds the library the image at path names relatively: searched is the image's own rpaths, and
    programs is ( directory, rpaths ) for each directory of programs.
    """
    own = os.path.dirname( path )
    prefix, _, rest = library.partition( '/' )
    places = [ ( own, searched ) ] + programs

    if prefix == '@loader_path':
        candidates = [ os.path.join( own, rest ) ]
    elif prefix == '@executable_path':
        candidates = [ os.path.join( directory, rest ) for directory, _ in places ]
    else:
        candidates = [ os.path.join( re.sub( '@loader_path|@executable_path', directory, rpath ), rest )
                       for directory, rpaths_there in places for rpath in rpaths_there ]

    return any( os.path.exists( candidate ) for candidate in candidates )


def run( command ):
    return subprocess.run( command, check = True, capture_output = True, text = True ).stdout


def check( roots, maximum, run = run, relocatable = False, excluded = () ):
    """( the problems found, the number of Mach-O files and archives looked at )"""
    found = [ ( path, kind_of( path ) ) for path in files_under( roots, excluded ) ]
    found = [ ( path, kind ) for path, kind in found if kind ]
    prefixes = tuple( os.path.realpath( root ) + os.sep for root in roots if os.path.isdir( root ) )
    problems = []
    searched = { path: rpaths( run( [ 'otool', '-l', path ] ) ) for path, kind in found if kind == 'image' }
    programs = {}

    for path, rpaths_there in searched.items():
        if os.path.basename( os.path.dirname( path ) ) in PROGRAM_DIRECTORIES:
            programs.setdefault( os.path.dirname( path ), [] ).extend( rpaths_there )

    for path, kind in found:
        command = [ 'vtool', '-show-build', path ] if kind == 'image' else [ 'otool', '-l', path ]
        versions = minimum_versions( run( command ) )

        if not versions and kind == 'image':
            problems.append( '%s: says no minimum version' % path )

        too_new = sorted( { item for item in versions if version( item ) > version( maximum ) }, key = version )

        if too_new:
            problems.append( '%s: needs macOS %s' % ( path, ', '.join( too_new ) ) )

        if kind != 'image':
            continue

        for directory in searched[ path ] if relocatable else []:
            if directory.startswith( '/' ) and not directory.startswith( SYSTEM_PREFIXES ) \
                    and not ( os.path.realpath( directory ) + os.sep ).startswith( prefixes ):
                problems.append( '%s: looks for libraries in %s' % ( path, directory ) )

        # a library's first entry is its own name, not one it loads
        own_name = run( [ 'otool', '-D', path ] ).splitlines()[ 1: ]

        linked = [ library for library in linked_libraries( run( [ 'otool', '-L', path ] ) )
                   if library not in own_name ]

        # the loader of macOS 15 refuses an image which names a library twice
        for library in sorted( { item for item in linked if linked.count( item ) > 1 } ):
            problems.append( '%s: links %s twice' % ( path, library ) )

        for library in dict.fromkeys( linked ):

            if library.startswith( SYSTEM_PREFIXES ):
                continue

            if library.startswith( RELATIVE_PREFIXES ):
                if not is_found( library, path, searched[ path ], list( programs.items() ) ):
                    problems.append( '%s: %s is not where it looks' % ( path, library ) )
            elif not os.path.realpath( library ).startswith( prefixes ):
                problems.append( '%s: links %s' % ( path, library ) )

    return problems, len( found )


def main( arguments ):
    parser = argparse.ArgumentParser( description = __doc__.split( '\n\n' )[ 0 ] )
    parser.add_argument( '--maximum', required = True, help = 'the highest minimum macOS version allowed' )
    parser.add_argument( '--relocatable', action = 'store_true', help = 'fail on an rpath outside what is checked' )
    parser.add_argument( '--exclude', action = 'append', default = [], help = 'a directory not to look into' )
    parser.add_argument( 'roots', nargs = '+' )
    options = parser.parse_args( arguments )
    problems, count = check( options.roots, options.maximum, relocatable = options.relocatable,
                            excluded = options.exclude )

    for problem in problems:
        print( problem )

    if not count:
        print( 'no Mach-O file under %s' % ', '.join( options.roots ) )
        return 1

    print( '%d Mach-O files and archives, %d problems' % ( count, len( problems ) ) )
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit( main( sys.argv[ 1: ] ) )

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
Adds to a Linux package's THIRD-PARTY-LICENSES.txt what the build itself says went into it, so that a library that is
linked or compiled in cannot be left out of the list (#228):

  - every library the packaged programs need from the system (their NEEDED entries, and those they load while they
    run), with the Debian package it comes from;
  - every system package whose headers or static libraries the compiler or linker read, from ninja's dependency log and
    link lines, which no program file shows;
  - every part of thirdparty/ that a source file or header of was compiled, each of which must already have an entry in
    the list, or this fails.

Usage: linked_components.py --stage <staged root> --build <build tree> --source <source tree> --list <list file>
"""

import argparse
import os
import re
import subprocess
import sys

# Libraries the programs load while they run, so that no program file names them: the circuit simulator and Vulkan
LOADED = ( 'libngspice.so.0', 'libvulkan.so.1' )

MARKER = 'Libraries the programs load from the system'


def output( command, **keywords ):
    return subprocess.run( command, stdout = subprocess.PIPE, text = True, check = True, **keywords ).stdout


def owning_packages( paths ):
    """{path: package} for the paths a Debian package installed; usr-merged paths are looked up both ways."""
    candidates = {}

    for path in paths:
        real = os.path.realpath( path )
        candidates[path] = [ real, real[4:] if real.startswith( '/usr/' ) else '/usr' + real, path ]

    names = sorted( { name for group in candidates.values() for name in group } )
    owners = {}

    for start in range( 0, len( names ), 500 ):
        # dpkg-query exits 1 when any name has no owner, and prints the others all the same
        found = subprocess.run( [ 'dpkg-query', '-S' ] + names[start:start + 500], stdout = subprocess.PIPE,
                                stderr = subprocess.DEVNULL, text = True ).stdout

        for line in found.splitlines():
            packages, _, name = line.partition( ': ' )

            if name and not packages.startswith( 'diversion ' ):
                owners[name] = packages.split( ',' )[0].split( ':' )[0]

    return { path: next( ( owners[name] for name in group if name in owners ), None )
             for path, group in candidates.items() }


def package_details( package ):
    # a package installed for two architectures answers once for each: the first line will do
    answer = output( [ 'dpkg-query', '-W', '-f', '${Version}\t${source:Package}\n', package ] ).splitlines()[0]
    version, source = answer.split( '\t' )
    return '%s %s, source %s' % ( package, version, source )


def staged_programs( stage ):
    found = []

    for directory, _, names in os.walk( stage ):
        for name in names:
            path = os.path.join( directory, name )

            if not os.path.islink( path ):
                with open( path, 'rb' ) as handle:
                    if handle.read( 4 ) == b'\x7fELF':
                        found.append( path )

    return found


def needed_libraries( stage ):
    """{soname: path} of what the programs in stage need from the system."""
    programs = staged_programs( stage )
    own_directories = sorted( { os.path.dirname( path ) for path in programs if '.so' in os.path.basename( path ) } )
    own_names = { os.path.basename( path ) for path in programs }

    for directory, _, names in os.walk( stage ):
        own_names.update( name for name in names if os.path.islink( os.path.join( directory, name ) ) )

    environment = dict( os.environ, LD_LIBRARY_PATH = ':'.join( own_directories ) )
    libraries = {}

    for program in programs:
        needed = re.findall( r'^\s*NEEDED\s+(\S+)', output( [ 'objdump', '-p', program ] ), re.MULTILINE )
        resolved = dict( re.findall( r'^\s*(\S+) => (\S+)', output( [ 'ldd', program ], env = environment ),
                                     re.MULTILINE ) )

        for soname in needed:
            if soname not in own_names:
                libraries[soname] = resolved.get( soname ) or '/lib64/' + soname

    known = dict( re.findall( r'^\s*(\S+) \(libc6,x86-64[^)]*\) => (\S+)', output( [ 'ldconfig', '-p' ] ),
                              re.MULTILINE ) )

    for soname in LOADED:
        if soname in known:
            libraries[soname] = known[soname]

    return libraries


def compiled_inputs( build, source ):
    """The files the compiler and linker read that are not the build's own: ( system files, parts of thirdparty/ )."""
    read = set()

    for line in output( [ 'ninja', '-C', build, '-t', 'deps' ] ).splitlines():
        if line.startswith( '    ' ):
            read.add( line.strip() )

    # static libraries named on a link line, which have no dependency entry of their own
    with open( os.path.join( build, 'build.ninja' ), encoding = 'utf-8', errors = 'replace' ) as handle:
        read.update( re.findall( r'(?<![\w=])(/(?:usr|lib|opt)/[^\s:|$]+\.a)\b', handle.read() ) )

    system, thirdparty = set(), set()

    for path in read:
        absolute = os.path.normpath( os.path.join( build, path ) )

        if absolute.startswith( os.path.join( source, 'thirdparty' ) + os.sep ):
            thirdparty.add( os.path.relpath( absolute, os.path.join( source, 'thirdparty' ) ).split( os.sep )[0] )
        elif not absolute.startswith( ( source + os.sep, build + os.sep ) ):
            system.add( absolute )

    return system, sorted( thirdparty )


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--stage', required = True )
    parser.add_argument( '--build', required = True )
    parser.add_argument( '--source', required = True )
    parser.add_argument( '--list', required = True )
    arguments = parser.parse_args()
    build = os.path.realpath( arguments.build )
    source = os.path.realpath( arguments.source )

    with open( arguments.list, encoding = 'utf-8' ) as handle:
        text = handle.read()

    if MARKER in text:
        print( 'linked_components.py: %s already has the sections' % arguments.list, file = sys.stderr )
        return 1

    libraries = needed_libraries( arguments.stage )
    system, thirdparty = compiled_inputs( build, source )

    if not libraries or not system or not thirdparty:
        print( 'linked_components.py: found %d libraries, %d system files and %d parts of thirdparty/: the build '
               'tree says too little to be believed' % ( len( libraries ), len( system ), len( thirdparty ) ),
               file = sys.stderr )
        return 1

    unlisted = [ name for name in thirdparty if not re.search( r'third-?party/%s\b' % re.escape( name ), text ) ]

    if unlisted:
        print( 'linked_components.py: compiled in, but without an entry in the third-party list (add its license '
               'file or a source notice in cmake/KictiumNotices.cmake): %s' % ', '.join( unlisted ), file = sys.stderr )
        return 1

    owners = owning_packages( sorted( set( libraries.values() ) | system ) )
    unowned = sorted( path for path in set( libraries.values() ) | system if owners[path] is None )

    if unowned:
        print( 'linked_components.py: from no Debian package, so that nothing says under what license: %s'
               % ', '.join( unowned[:20] ), file = sys.stderr )
        return 1

    lines = [ MARKER, '-' * len( MARKER ), '',
              'What the programs of this package need or load at run time. They are not part of the package; each '
              'comes from', 'the distribution\'s package named, whose license is /usr/share/doc/<package>/copyright.',
              '' ]

    for soname in sorted( libraries ):
        lines.append( '    %s (%s)' % ( soname, package_details( owners[libraries[soname]] ) ) )

    title = 'Code of system development packages compiled into these programs'
    lines += [ '', title, '-' * len( title ), '',
               'The packages whose headers or static libraries the build read, by its own record of what it read.',
               'Their licenses are at /usr/share/doc/<package>/copyright where the package was built.', '' ]
    lines += [ '    %s' % package_details( package ) for package in sorted( { owners[path] for path in system } ) ]
    lines += [ '', 'Parts of thirdparty/ built into these programs: %s' % ', '.join( thirdparty ), '' ]

    with open( arguments.list, 'a', encoding = 'utf-8' ) as handle:
        handle.write( '\n'.join( lines ) )

    print( 'third-party list: %d run-time libraries, %d development packages, %d parts of thirdparty/' % (
           len( libraries ), len( { owners[path] for path in system } ), len( thirdparty ) ) )
    return 0


if __name__ == '__main__':
    sys.exit( main() )

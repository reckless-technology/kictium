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
Adds to the application's THIRD-PARTY-LICENSES.txt what the application and its build themselves say went into it, and
puts each such library's license beside it; fails on anything that nothing names.

  - every Mach-O file in the application is Kictium's own build, wxWidgets, ngspice or a file of a vcpkg port;
  - every header the compiler and linker read, by ninja's dependency log, is the tree's, Apple's or one of those;
  - every part of thirdparty/ that was compiled has an entry already (as for the Linux packages, #228).

Usage: third_party.py --app <Kictium.app> --build <build tree> --source <source tree> --installed <vcpkg installed>
           --triplet <triplet> --wxwidgets <prefix> --wxwidgets-license <file> --ngspice <prefix>
           --ngspice-license <file>
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname( os.path.abspath( __file__ ) )
sys.path[ 0:0 ] = [ HERE, os.path.join( HERE, '..', '..', 'tools', 'reckless' ) ]

import check_macho
import linked_components

MARKER = 'Libraries inside this application'

# Where Apple's compiler, SDK and system headers are
APPLE = ( '/Applications/Xcode', '/Library/Developer/', '/System/', '/usr/include/' )


def vcpkg_ports( installed, triplet ):
    """( { path below the triplet's directory: port }, { port: version } ) by vcpkg's own record."""
    files, versions = {}, {}
    info = os.path.join( installed, 'vcpkg', 'info' )

    for name in sorted( os.listdir( info ) ):
        match = re.fullmatch( r'([^_]+)_(.+)_%s\.list' % re.escape( triplet ), name )

        if not match:
            continue

        versions[ match.group( 1 ) ] = match.group( 2 )

        with open( os.path.join( info, name ), encoding = 'utf-8' ) as handle:
            for line in handle:
                path = line.strip()

                if path.startswith( triplet + '/' ) and not path.endswith( '/' ):
                    files[ path[ len( triplet ) + 1: ] ] = match.group( 1 )

    return files, versions


def owners_of( binaries, system, build_names, ports, triplet_directory, prefixes ):
    """
    ( { Mach-O name: component }, components only the build read, what nothing names ).  A component is a vcpkg port or
    a name of prefixes, which maps names to directories.
    """
    shipped_names = {}

    for path, port in ports.items():
        if path.startswith( 'lib/' ):
            shipped_names[ os.path.basename( path ) ] = port

    for name, prefix in prefixes.items():
        for directory, _, names in os.walk( os.path.join( prefix, 'lib' ) ):
            shipped_names.update( dict.fromkeys( names, name ) )

    shipped, read, unknown = {}, set(), []

    for path in binaries:
        name = os.path.basename( path )

        if name in shipped_names:
            shipped[ name ] = shipped_names[ name ]
        elif name not in build_names:
            unknown.append( path )

    for path in sorted( system ):
        inside = next( ( name for name, prefix in prefixes.items() if path.startswith( prefix + os.sep ) ), None )

        if inside:
            read.add( inside )
        elif path.startswith( triplet_directory + os.sep ) and os.path.relpath( path, triplet_directory ) in ports:
            read.add( ports[ os.path.relpath( path, triplet_directory ) ] )
        elif not path.startswith( APPLE ):
            unknown.append( path )

    return shipped, read - set( shipped.values() ), unknown


def section( title, lines ):
    return [ title, '-' * len( title ), '' ] + lines + [ '' ]


def main():
    parser = argparse.ArgumentParser( description = __doc__ )

    for name in ( 'app', 'build', 'source', 'installed', 'triplet', 'wxwidgets', 'wxwidgets-license', 'ngspice',
                  'ngspice-license' ):
        parser.add_argument( '--' + name, required = True )

    options = parser.parse_args()
    build = os.path.realpath( options.build )
    source = os.path.realpath( options.source )
    installed = os.path.realpath( options.installed )
    triplet_directory = os.path.join( installed, options.triplet )
    notices = os.path.join( options.app, 'Contents', 'Resources', 'notices' )
    listing = os.path.join( notices, 'THIRD-PARTY-LICENSES.txt' )

    with open( listing, encoding = 'utf-8' ) as handle:
        text = handle.read()

    if MARKER in text:
        print( 'third_party.py: %s already has the sections' % listing, file = sys.stderr )
        return 1

    binaries = [ path for path in check_macho.files_under( [ options.app ] )
                 if check_macho.kind_of( path ) == 'image' ]
    system, thirdparty = linked_components.compiled_inputs( build, source )

    if not binaries or not system or not thirdparty:
        print( 'third_party.py: found %d programs, %d files read and %d parts of thirdparty/: too little to be '
               'believed' % ( len( binaries ), len( system ), len( thirdparty ) ), file = sys.stderr )
        return 1

    ports, versions = vcpkg_ports( installed, options.triplet )
    prefixes = { 'wxwidgets': os.path.realpath( options.wxwidgets ), 'ngspice': os.path.realpath( options.ngspice ) }
    build_names = { name for _, _, names in os.walk( build ) for name in names }
    shipped, read, unknown = owners_of( binaries, { os.path.realpath( path ) for path in system }, build_names, ports,
                                        triplet_directory, prefixes )

    if unknown:
        print( 'third_party.py: nothing says what these are, or under what license:\n  %s'
               % '\n  '.join( unknown[ :40 ] ), file = sys.stderr )
        return 1

    unlisted = [ name for name in thirdparty if not re.search( r'third-?party/%s\b' % re.escape( name ), text ) ]

    if unlisted:
        print( 'third_party.py: compiled in, but without an entry in the third-party list: %s'
               % ', '.join( unlisted ), file = sys.stderr )
        return 1

    licenses = { 'wxwidgets': options.wxwidgets_license, 'ngspice': options.ngspice_license }

    for component in sorted( set( shipped.values() ) | read ):
        license_file = licenses.get( component,
                                     os.path.join( triplet_directory, 'share', component, 'copyright' ) )

        if not os.path.isfile( license_file ):
            print( 'third_party.py: no license text for %s at %s' % ( component, license_file ), file = sys.stderr )
            return 1

        os.makedirs( os.path.join( notices, component ), exist_ok = True )
        shutil.copyfile( license_file, os.path.join( notices, component, 'copyright' ) )

    def described( component ):
        version = ' ' + versions[ component ] if component in versions else ''
        return '%s%s (license: %s/copyright)' % ( component, version, component )

    lines = section( MARKER, [ '    %s: %s' % ( name, described( shipped[ name ] ) ) for name in sorted( shipped ) ] )
    lines += section( 'Libraries whose headers or static libraries the build read, and which add no file',
                      [ '    ' + described( component ) for component in sorted( read ) ] )
    lines += [ 'Parts of thirdparty/ built into these programs: %s' % ', '.join( thirdparty ), '' ]

    with open( listing, 'a', encoding = 'utf-8' ) as handle:
        handle.write( '\n' + '\n'.join( lines ) )

    print( 'third-party list: %d libraries in the application, %d more read by the build, %d parts of thirdparty/'
           % ( len( shipped ), len( read ), len( thirdparty ) ) )
    return 0


if __name__ == '__main__':
    sys.exit( main() )

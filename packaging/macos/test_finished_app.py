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
"""Tests of third_party.py and check_app.py on made-up trees."""

import os
import tempfile
import unittest

import check_app
import third_party


def make( path, content = '' ):
    os.makedirs( os.path.dirname( path ), exist_ok = True )

    with open( path, 'w', encoding = 'utf-8' ) as handle:
        handle.write( content )


class Owners( unittest.TestCase ):
    def setUp( self ):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup( self.directory.cleanup )
        root = self.directory.name
        self.triplet = os.path.join( root, 'installed', 'triplet' )
        self.wx = os.path.join( root, 'wx' )
        make( os.path.join( self.wx, 'lib', 'libwx.dylib' ) )
        make( os.path.join( root, 'installed', 'vcpkg', 'info', 'zlib_1.3_triplet.list' ),
              'triplet/\ntriplet/lib/\ntriplet/lib/libz.dylib\ntriplet/include/zlib.h\n' )
        make( os.path.join( root, 'installed', 'vcpkg', 'info', 'glm_1.0_triplet.list' ), 'triplet/include/glm.hpp\n' )
        self.ports, self.versions = third_party.vcpkg_ports( os.path.join( root, 'installed' ), 'triplet' )

    def owners( self, binaries, system ):
        return third_party.owners_of( binaries, set( system ), { 'kictium' }, self.ports, self.triplet,
                                      { 'wxwidgets': self.wx } )

    def test_each_is_named( self ):
        shipped, read, unknown = self.owners(
            [ 'app/libz.dylib', 'app/libwx.dylib', 'app/kictium' ],
            [ os.path.join( self.triplet, 'include', 'glm.hpp' ), os.path.join( self.triplet, 'include', 'zlib.h' ),
              '/Applications/Xcode.app/usr/include/stdio.h' ] )
        self.assertEqual( shipped, { 'libz.dylib': 'zlib', 'libwx.dylib': 'wxwidgets' } )
        self.assertEqual( read, { 'glm' } )
        self.assertEqual( unknown, [] )
        self.assertEqual( self.versions[ 'zlib' ], '1.3' )

    def test_unknown_library_and_header_fail( self ):
        unknown = self.owners( [ 'app/libstranger.dylib' ], [ '/opt/homebrew/include/other.h' ] )[ 2 ]
        self.assertEqual( unknown, [ 'app/libstranger.dylib', '/opt/homebrew/include/other.h' ] )


class Application( unittest.TestCase ):
    def test_identifier_and_rank( self ):
        information = { 'CFBundleIdentifier': 'org.kicad.kicad',
                        'CFBundleDocumentTypes': [ { 'CFBundleTypeName': 'board', 'LSHandlerRank': 'Owner' },
                                                   { 'CFBundleTypeName': 'step', 'LSHandlerRank': 'Alternate' } ] }
        self.assertEqual( len( check_app.plist_problems( 'Info.plist', information ) ), 2 )
        self.assertEqual( check_app.plist_problems( 'Info.plist', { 'CFBundleIdentifier': 'com.example.ours' } ), [] )

    def test_empty_application_fails( self ):
        with tempfile.TemporaryDirectory() as directory:
            self.assertEqual( len( check_app.check( directory )[ 0 ] ), len( check_app.NEEDED ) )


if __name__ == '__main__':
    unittest.main()

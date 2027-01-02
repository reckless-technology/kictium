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
"""check_macho.py reads what vtool and otool print, and fails what it should; run with canned output, on any system."""

import os
import sys
import tempfile
import unittest

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import check_macho

BUILD = '''%s (architecture arm64):
Load command 10
      cmd LC_BUILD_VERSION
  cmdsize 32
 platform MACOS
    minos %s
      sdk 27.0
'''
LINKS = '''%s:
\t@rpath/libours.dylib (compatibility version 1.0.0, current version 1.0.0)
\t/usr/lib/libSystem.B.dylib (compatibility version 1.0.0, current version 1356.0.0)
%s'''
RPATH = '''Load command 12
          cmd LC_RPATH
      cmdsize 48
         path %s (offset 12)
'''


class CHECK_MACHO( unittest.TestCase ):
    def setUp( self ):
        self.directory = tempfile.TemporaryDirectory()
        self.library = os.path.join( self.directory.name, 'libours.dylib' )

        with open( self.library, 'wb' ) as handle:
            handle.write( b'\xcf\xfa\xed\xfe' + bytes( 28 ) )

        with open( os.path.join( self.directory.name, 'readme' ), 'w' ) as handle:
            handle.write( 'no Mach-O\n' )

    def tearDown( self ):
        self.directory.cleanup()

    def check( self, minimum = '15.0', extra = '', rpath = '@loader_path', relocatable = True ):
        def run( command ):
            if command[ :2 ] == [ 'otool', '-D' ]:
                return '%s:\n@rpath/libself.dylib\n' % command[ -1 ]

            if command[ :2 ] == [ 'otool', '-L' ]:
                return LINKS % ( command[ -1 ], extra )

            if command[ :2 ] == [ 'otool', '-l' ]:
                return RPATH % rpath

            return BUILD % ( command[ -1 ], minimum )

        return check_macho.check( [ self.directory.name ], '15.0', run = run, relocatable = relocatable )

    def test_good_library_passes( self ):
        self.assertEqual( self.check(), ( [], 1 ) )

    def test_newer_minimum_fails( self ):
        self.assertEqual( self.check( minimum = '27.0' )[ 0 ], [ self.library + ': needs macOS 27.0' ] )

    def test_homebrew_library_fails( self ):
        line = '\t/opt/homebrew/opt/x/lib/libx.dylib (compatibility version 1.0.0, current version 1.0.0)\n'
        self.assertEqual( self.check( extra = line )[ 0 ],
                          [ self.library + ': links /opt/homebrew/opt/x/lib/libx.dylib' ] )

    def test_missing_rpath_library_fails( self ):
        line = '\t@rpath/libgone.dylib (compatibility version 1.0.0, current version 1.0.0)\n'
        self.assertEqual( self.check( extra = line )[ 0 ],
                          [ self.library + ': @rpath/libgone.dylib is not where it looks' ] )

    def test_rpath_outside_fails( self ):
        self.assertIn( self.library + ': looks for libraries in /opt/homebrew/lib',
                       self.check( rpath = '/opt/homebrew/lib' )[ 0 ] )
        self.assertNotIn( self.library + ': looks for libraries in /opt/homebrew/lib',
                          self.check( rpath = '/opt/homebrew/lib', relocatable = False )[ 0 ] )

    def test_rpath_inside_passes( self ):
        self.assertEqual( self.check( rpath = self.directory.name )[ 0 ], [] )

    def test_library_elsewhere_in_the_tree_fails( self ):
        os.mkdir( os.path.join( self.directory.name, 'elsewhere' ) )

        with open( os.path.join( self.directory.name, 'elsewhere', 'libdeep.dylib' ), 'wb' ) as handle:
            handle.write( b'not looked at' )

        line = '\t@rpath/libdeep.dylib (compatibility version 1.0.0, current version 1.0.0)\n'
        self.assertEqual( self.check( extra = line )[ 0 ],
                          [ self.library + ': @rpath/libdeep.dylib is not where it looks' ] )

    def test_library_found_by_a_program_rpath_passes( self ):
        for name in ( 'MacOS', 'Frameworks' ):
            os.mkdir( os.path.join( self.directory.name, name ) )

        program = os.path.join( self.directory.name, 'MacOS', 'program' )

        with open( program, 'wb' ) as handle:
            handle.write( b'\xcf\xfa\xed\xfe' + bytes( 28 ) )

        with open( os.path.join( self.directory.name, 'Frameworks', 'libfar.dylib' ), 'wb' ) as handle:
            handle.write( b'not looked at' )

        line = '\t@rpath/libfar.dylib (compatibility version 1.0.0, current version 1.0.0)\n'

        def run( command ):
            if command[ :2 ] == [ 'otool', '-D' ]:
                return '%s:\n' % command[ -1 ]

            if command[ :2 ] == [ 'otool', '-L' ]:
                return LINKS % ( command[ -1 ], line if command[ -1 ] == self.library else '' )

            if command[ :2 ] == [ 'otool', '-l' ]:
                return RPATH % ( '@loader_path/../Frameworks' if command[ -1 ] == program else '@loader_path' )

            return BUILD % ( command[ -1 ], '15.0' )

        problems = check_macho.check( [ self.directory.name ], '15.0', run = run )[ 0 ]
        self.assertNotIn( self.library + ': @rpath/libfar.dylib is not where it looks', problems )


    def test_library_linked_twice_fails( self ):
        line = '\t@rpath/libours.dylib (compatibility version 1.0.0, current version 1.0.0)\n'
        self.assertEqual( self.check( extra = line )[ 0 ], [ self.library + ': links @rpath/libours.dylib twice' ] )

    def test_own_name_is_not_a_library_to_find( self ):
        line = '\t@rpath/libself.dylib (compatibility version 1.0.0, current version 1.0.0)\n'
        self.assertEqual( self.check( extra = line )[ 0 ], [] )

    def test_excluded_directory_is_not_looked_into( self ):
        tools = os.path.join( self.directory.name, 'tools' )
        os.mkdir( tools )

        with open( os.path.join( tools, 'tool' ), 'wb' ) as handle:
            handle.write( b'\xcf\xfa\xed\xfe' + bytes( 28 ) )

        self.assertEqual( [ path for path in check_macho.files_under( [ self.directory.name ], [ tools ] )
                            if path.endswith( 'tool' ) ], [] )


if __name__ == '__main__':
    unittest.main()

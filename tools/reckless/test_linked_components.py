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
linked_components.py with what it reads from the system replaced: it lists every library, development package and part
of thirdparty/ it is told of, and fails rather than write a list that leaves one out: a part of thirdparty/ with no
entry, a file of no package, or a build tree that says nothing.
"""

import contextlib
import io
import os
import sys
import tempfile
import unittest
from unittest import mock

import linked_components

ENTRY = 'clipper2\n    License: BSL-1.0\n    License text: third-party/clipper2/LICENSE, installed beside this list\n'


class LinkedComponents( unittest.TestCase ):
    def run_with( self, libraries, system, thirdparty, owners, entry = ENTRY ):
        with tempfile.TemporaryDirectory() as directory:
            listing = os.path.join( directory, 'THIRD-PARTY-LICENSES.txt' )

            with open( listing, 'w' ) as handle:
                handle.write( entry )

            arguments = [ 'linked_components.py', '--stage', directory, '--build', directory, '--source', directory,
                          '--list', listing ]

            with mock.patch.object( sys, 'argv', arguments ), \
                 mock.patch.object( linked_components, 'needed_libraries', return_value = libraries ), \
                 mock.patch.object( linked_components, 'compiled_inputs', return_value = ( system, thirdparty ) ), \
                 mock.patch.object( linked_components, 'owning_packages',
                                    side_effect = lambda paths: { path: owners.get( path ) for path in paths } ), \
                 mock.patch.object( linked_components, 'package_details', side_effect = lambda name: name + ' 1' ), \
                 contextlib.redirect_stdout( io.StringIO() ), contextlib.redirect_stderr( io.StringIO() ) as errors:
                status = linked_components.main()

            with open( listing ) as handle:
                return status, handle.read(), errors.getvalue()

    LIBRARIES = { 'libz.so.1': '/lib/libz.so.1' }
    SYSTEM = { '/usr/include/boost/x.hpp' }
    OWNERS = { '/lib/libz.so.1': 'zlib1g', '/usr/include/boost/x.hpp': 'libboost-dev' }

    def test_lists_what_it_is_told_of( self ):
        status, text, errors = self.run_with( self.LIBRARIES, self.SYSTEM, [ 'clipper2' ], self.OWNERS )
        self.assertEqual( status, 0, errors )
        self.assertIn( '    libz.so.1 (zlib1g 1)\n', text )
        self.assertIn( '    libboost-dev 1\n', text )
        self.assertIn( 'Parts of thirdparty/ built into these programs: clipper2\n', text )

    def test_fails_on_thirdparty_code_without_an_entry( self ):
        status, text, errors = self.run_with( self.LIBRARIES, self.SYSTEM, [ 'clipper2', 'newlib' ], self.OWNERS )
        self.assertEqual( status, 1 )
        self.assertIn( 'newlib', errors )
        self.assertEqual( text, ENTRY )

    def test_fails_on_a_file_of_no_package( self ):
        status, _, errors = self.run_with( self.LIBRARIES, { '/opt/x/y.h' }, [ 'clipper2' ], self.OWNERS )
        self.assertEqual( status, 1 )
        self.assertIn( '/opt/x/y.h', errors )

    def test_fails_when_the_build_says_nothing( self ):
        status, _, _ = self.run_with( self.LIBRARIES, set(), [], self.OWNERS )
        self.assertEqual( status, 1 )


if __name__ == '__main__':
    unittest.main()

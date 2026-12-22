#!/usr/bin/env python3
#
#  This program source code file is part of Kictium, a free EDA CAD application derived from KiCad.
#
#  Copyright Reckless Technology.
#
#  This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
#  License as published by the Free Software Foundation, version 3 of the License.
#
#  This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
#  warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
#  details.
#
#  You should have received a copy of the GNU General Public License along with this program.  If not, see
#  <https://www.gnu.org/licenses/>.
#
#  SPDX-License-Identifier: GPL-3.0-only
#
"""The rules of check_kept_tree.py (#771), each on a scratch tree with a made-up Homebrew."""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import check_kept_tree


FAKE_BREW = '''#!/bin/sh
if [ -f "{prefix}/broken" ]; then echo "brew is broken" >&2; exit 1; fi
case "$1" in
    --prefix) echo "{prefix}" ;;
    deps) cat "{prefix}/dependencies" ;;
    *) exit 2 ;;
esac
'''


class CheckKeptTreeTest( unittest.TestCase ):
    def setUp( self ):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup( scratch.cleanup )
        root = Path( scratch.name ).resolve()

        self.prefix = root / 'homebrew'
        self.tree = root / 'kept' / 'build'
        self.object = self.tree / 'old.o'

        ( root / 'bin' ).mkdir()
        brew = root / 'bin' / 'brew'
        ( self.prefix / 'opt' ).mkdir( parents=True )
        brew.write_text( FAKE_BREW.format( prefix=self.prefix ), encoding='utf-8' )
        brew.chmod( 0o755 )
        ( self.prefix / 'dependencies' ).write_text( 'zlib\n', encoding='utf-8' )

        old_path = os.environ['PATH']
        self.addCleanup( os.environ.__setitem__, 'PATH', old_path )
        os.environ['PATH'] = f'{brew.parent}{os.pathsep}{old_path}'

        self.install( 'libgit2', '1.9.7' )
        self.install( 'zlib', '1.3' )

    def install( self, formula, version ):
        ( self.prefix / 'Cellar' / formula / version ).mkdir( parents=True, exist_ok=True )
        link = self.prefix / 'opt' / formula
        link.unlink( missing_ok=True )
        link.symlink_to( Path( '..' ) / 'Cellar' / formula / version )

    def check( self ):
        """Run the check; returns whether it kept the tree, and what it printed."""
        output = io.StringIO()

        with contextlib.redirect_stdout( output ):
            is_kept = check_kept_tree.check_tree( self.tree, ['libgit2'] )

        return is_kept, output.getvalue()

    def build( self ):
        """A first check and a build, which leaves an object in the tree."""
        self.check()
        self.object.write_text( 'object', encoding='utf-8' )

    def test_an_unchanged_tree_is_kept( self ):
        self.build()

        for _ in range( 2 ):
            is_kept, output = self.check()
            self.assertTrue( is_kept )
            self.assertIn( 'its 2 Homebrew formulas are unchanged', output )
            self.assertTrue( self.object.exists() )

    def test_an_upgrade_deletes_the_tree_once( self ):
        self.build()
        self.install( 'libgit2', '1.9.8' )
        is_kept, output = self.check()

        self.assertFalse( is_kept )
        self.assertIn( 'libgit2: libgit2/1.9.7 -> libgit2/1.9.8', output )
        self.assertNotIn( 'zlib', output )
        self.assertFalse( self.object.exists() )
        self.assertTrue( self.check()[0] )

    def test_an_upgraded_dependency_deletes_the_tree( self ):
        self.build()
        self.install( 'zlib', '1.4' )
        is_kept, output = self.check()

        self.assertFalse( is_kept )
        self.assertIn( 'zlib: zlib/1.3 -> zlib/1.4', output )
        self.assertFalse( self.object.exists() )

    def test_a_new_dependency_deletes_the_tree( self ):
        self.build()
        self.install( 'pcre2', '10.1' )
        ( self.prefix / 'dependencies' ).write_text( 'pcre2\nzlib\n', encoding='utf-8' )
        is_kept, output = self.check()

        self.assertFalse( is_kept )
        self.assertIn( 'pcre2: not used -> pcre2/10.1', output )

    def test_a_tree_with_no_usable_record_is_deleted( self ):
        for record in ( None, 'not json', '[]' ):
            with self.subTest( record=record ):
                self.build()
                path = self.tree / check_kept_tree.RECORD_NAME
                path.unlink() if record is None else path.write_text( record, encoding='utf-8' )
                is_kept, output = self.check()

                self.assertFalse( is_kept )
                self.assertIn( 'no record', output )
                self.assertFalse( self.object.exists() )

    def test_no_tree_starts_a_recorded_one( self ):
        is_kept, output = self.check()

        self.assertFalse( is_kept )
        self.assertIn( 'There is no kept build tree', output )
        self.assertTrue( ( self.tree / check_kept_tree.RECORD_NAME ).exists() )
        self.assertTrue( self.check()[0] )

    def check_unreadable_homebrew( self, message ):
        self.build()
        self.unreadable()
        is_kept, output = self.check()

        self.assertFalse( is_kept )
        self.assertIn( 'Homebrew could not be read: ', output )
        self.assertIn( message, output )
        self.assertFalse( self.tree.exists() )

        # The next build makes a tree with no record, so it goes too, although Homebrew can be read again
        self.tree.mkdir()
        self.readable()
        self.assertFalse( self.check()[0] )

    def test_a_failing_brew_deletes_the_tree( self ):
        self.unreadable = ( self.prefix / 'broken' ).touch
        self.readable = ( self.prefix / 'broken' ).unlink
        self.check_unreadable_homebrew( 'brew is broken' )

    def test_a_missing_brew_deletes_the_tree( self ):
        path = os.environ['PATH']
        self.unreadable = lambda: os.environ.__setitem__( 'PATH', str( self.prefix ) )
        self.readable = lambda: os.environ.__setitem__( 'PATH', path )
        self.check_unreadable_homebrew( 'No such file' )

    def test_a_formula_that_is_not_installed_deletes_the_tree( self ):
        self.unreadable = ( self.prefix / 'opt' / 'zlib' ).unlink
        self.readable = lambda: self.install( 'zlib', '1.3' )
        self.check_unreadable_homebrew( 'zlib is not installed' )

    def test_an_empty_or_relative_tree_is_refused( self ):
        script = Path( check_kept_tree.__file__ )

        for tree in ( '', '.', 'build' ):
            with self.subTest( tree=tree ):
                result = subprocess.run( [sys.executable, str( script ), '--tree', tree, 'libgit2'],
                                         capture_output=True, text=True, cwd=self.prefix )
                self.assertEqual( result.returncode, 2 )
                self.assertIn( 'must be an absolute path', result.stderr )
                self.assertTrue( ( self.prefix / 'opt' ).exists() )


if __name__ == '__main__':
    unittest.main()

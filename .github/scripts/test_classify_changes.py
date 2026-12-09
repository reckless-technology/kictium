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
"""The rules of classify-changes.py (#563), each on a change made in a scratch repository."""

import importlib.util
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path( __file__ ).resolve().with_name( 'classify-changes.py' )
spec = importlib.util.spec_from_file_location( 'classify_changes', SCRIPT )
classify_changes = importlib.util.module_from_spec( spec )
spec.loader.exec_module( classify_changes )

BASE_FILES = {
    'README.md': 'Kictium\n',
    'docs/reckless/notes.txt': 'notes\n',
    'pcb/pcb_text_help.md': 'help\n',
    'NOTICE': 'notice\n',
    'LICENSE.MIT': 'mit\n',
    'common/plain.cpp': 'int f()\n{\n    return 1;\n}\n',
    'common/strings.cpp': 'const char* s = "a b";\n',
    'common/raw.cpp': 'const char* r = R"(x)";\nint g()\n{\n    return 2;\n}\n',
    'common/macro.h': '#define M( a ) \\\n    ( a )\n',
    'CMakeLists.txt': 'add_library( x a.cpp )\n',
    'qa/tool.py': 'def f():\n    return 1\n',
    'qa/data/board.kicad_pcb': '(kicad_pcb (version 1))\n',
}


class ClassifyChanges( unittest.TestCase ):

    def setUp( self ):
        self.directory = tempfile.TemporaryDirectory()
        self.cwd = os.getcwd()
        os.chdir( self.directory.name )
        self.git( 'init', '-q' )
        self.git( 'config', 'user.name', 'Test' )
        self.git( 'config', 'user.email', 'test@example.invalid' )

        for path, text in BASE_FILES.items():
            self.write( path, text )

        self.base = self.commit()

    def tearDown( self ):
        os.chdir( self.cwd )
        self.directory.cleanup()

    def git( self, *args ):
        return subprocess.run( [ 'git', *args ], check = True, capture_output = True, text = True ).stdout.strip()

    def write( self, path, text ):
        Path( path ).parent.mkdir( parents = True, exist_ok = True )
        Path( path ).write_text( text )

    def commit( self ):
        self.git( 'add', '-A' )
        self.git( 'commit', '-q', '--allow-empty', '-m', 'change' )
        return self.git( 'rev-parse', 'HEAD' )

    def kinds( self ):
        return dict( classify_changes.classify( self.base, self.commit() ) )

    def test_documentation( self ):
        self.write( 'README.md', 'Kictium, a fork\n' )
        self.write( 'docs/reckless/notes.txt', 'more notes\n' )
        self.write( 'docs/reckless/new.md', 'new\n' )
        self.assertEqual( set( self.kinds().values() ), { 'documentation' } )

    def test_compiled_markdown_is_code( self ):
        self.write( 'pcb/pcb_text_help.md', 'help, edited\n' )
        self.assertEqual( self.kinds(), { 'pcb/pcb_text_help.md': 'code' } )

    def test_the_notice_files_are_code( self ):
        self.write( 'NOTICE', 'notice, edited\n' )
        os.remove( 'LICENSE.MIT' )
        self.write( 'LICENSE.ISC', 'isc\n' )
        self.assertEqual( set( self.kinds().values() ), { 'code' } )

    def test_whitespace( self ):
        self.write( 'common/plain.cpp', 'int f()\n{\n\n        return 1;   \n}\n' )
        self.write( 'CMakeLists.txt', 'add_library(  x  a.cpp )\n\n' )
        self.assertEqual( self.kinds(), { 'common/plain.cpp': 'whitespace', 'CMakeLists.txt': 'whitespace' } )

    def test_removing_a_space_between_tokens_is_code( self ):
        self.write( 'common/plain.cpp', 'intf()\n{\n    return 1;\n}\n' )
        self.assertEqual( self.kinds(), { 'common/plain.cpp': 'code' } )

    def test_a_line_with_a_quote_is_code( self ):
        self.write( 'common/strings.cpp', 'const char* s = "a  b";\n' )
        self.assertEqual( self.kinds(), { 'common/strings.cpp': 'code' } )

    def test_a_file_with_a_raw_string_is_code( self ):
        self.write( 'common/raw.cpp', 'const char* r = R"(x)";\nint g()\n{\n        return 2;\n}\n' )
        self.assertEqual( self.kinds(), { 'common/raw.cpp': 'code' } )

    def test_a_line_continuation_is_code( self ):
        self.write( 'common/macro.h', '#define M( a ) \\ \n    ( a )\n' )
        self.assertEqual( self.kinds(), { 'common/macro.h': 'code' } )

    def test_python_and_data_are_code( self ):
        self.write( 'qa/tool.py', 'def f():\n        return 1\n' )
        self.write( 'qa/data/board.kicad_pcb', '(kicad_pcb  (version 1))\n' )
        self.assertEqual( set( self.kinds().values() ), { 'code' } )

    def test_a_mode_change_is_code( self ):
        os.chmod( 'common/plain.cpp', 0o755 )
        self.assertEqual( self.kinds(), { 'common/plain.cpp': 'code' } )

    def test_a_renamed_document_and_a_renamed_source( self ):
        self.git( 'mv', 'README.md', 'docs/README.md' )
        self.git( 'mv', 'common/plain.cpp', 'common/renamed.cpp' )
        kinds = self.kinds()
        self.assertEqual( kinds['README.md -> docs/README.md'], 'documentation' )
        self.assertEqual( kinds['common/plain.cpp -> common/renamed.cpp'], 'code' )

    def test_the_verdict( self ):
        self.write( 'README.md', 'Kictium, a fork\n' )
        head = self.commit()
        verdict = subprocess.run( [ sys.executable, str( SCRIPT ), self.base, head ], check = True,
                                  capture_output = True, text = True, env = { **os.environ, 'GITHUB_OUTPUT': '' } )
        self.assertTrue( verdict.stdout.endswith( 'build=false\n' ) )

        self.write( 'common/plain.cpp', 'int f()\n{\n    return 2;\n}\n' )
        head = self.commit()
        verdict = subprocess.run( [ sys.executable, str( SCRIPT ), self.base, head ], check = True,
                                  capture_output = True, text = True, env = { **os.environ, 'GITHUB_OUTPUT': '' } )
        self.assertTrue( verdict.stdout.endswith( 'build=true\n' ) )


if __name__ == '__main__':
    unittest.main()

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
Test that the Kictium version and the KiCad base version come out apart.

It makes a scratch git repository holding an upstream-style tag (10.99.0, no v) and runs the real
cmake/BuildSteps/WriteVersionHeader.cmake on it, with the Kictium option on, as the build does.  Nothing is tagged in
the repository under test.

Usage: test_kictium_version.py --cmake <cmake> [--source <kicad source tree>]
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ENV = dict( os.environ, GIT_AUTHOR_NAME = 'Test', GIT_AUTHOR_EMAIL = 'test@example.invalid',
            GIT_COMMITTER_NAME = 'Test', GIT_COMMITTER_EMAIL = 'test@example.invalid', GIT_CONFIG_GLOBAL = os.devnull,
            GIT_CONFIG_SYSTEM = os.devnull )


def git( repo, *args ):
    subprocess.run( [ 'git', *args ], cwd = repo, check = True, env = ENV, capture_output = True )


def commit( repo, count ):
    for _ in range( count ):
        with open( repo / 'file.txt', 'a' ) as f:
            f.write( 'x\n' )
        git( repo, 'add', 'file.txt' )
        git( repo, 'commit', '-q', '-m', 'change' )


def versions( cmake, source, repo ):
    """Run WriteVersionHeader.cmake on repo, return the macros of the header it writes."""
    out = repo / 'out'
    out.mkdir( exist_ok = True )
    header = out / 'kicad_build_version.h'
    header.unlink( missing_ok = True )
    subprocess.run( [ cmake, '-DKICAD_VERSION_EXTRA=reckless',
                      '-DOUTPUT_FILE=' + header.as_posix(), '-DTEXT_OUTPUT_FILE=' + ( out / 'v.txt' ).as_posix(),
                      '-DSRC_PATH=' + repo.as_posix(),
                      '-DKICAD_CMAKE_MODULE_PATH=' + ( source / 'cmake' ).as_posix(), '-P',
                      ( source / 'cmake' / 'BuildSteps' / 'WriteVersionHeader.cmake' ).as_posix() ],
                   check = True, env = ENV, capture_output = True )
    return dict( re.findall( r'#define (\w+)\s+(.*)', header.read_text() ) ), repo


def unquote( value ):
    return value.strip( '"' )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument( '--cmake', required = True )
    parser.add_argument( '--source', default = str( Path( __file__ ).resolve().parents[2] ) )
    args = parser.parse_args()
    source = Path( args.source )
    failures = []

    def expect( what, actual, wanted ):
        if actual != wanted:
            failures.append( '%s: got %r, wanted %r' % ( what, actual, wanted ) )

    with tempfile.TemporaryDirectory() as tmp:
        repo = Path( tmp ) / 'repo'
        repo.mkdir()
        git( repo, 'init', '-q', '-b', 'main' )
        commit( repo, 3 )
        git( repo, 'tag', '-a', '10.99.0', '-m', 'upstream' )
        commit( repo, 2 )

        # No Kictium mark yet: 0.0 and every commit, and it says so.
        h, _ = versions( args.cmake, source, repo )
        expect( 'untagged version', unquote( h['KICTIUM_VERSION'] ), '0.0.5-untagged' )
        expect( 'untagged base', unquote( h['KICAD_VERSION'] ), '10.99.0-2-g' + unquote( h['KICAD_COMMIT_HASH'] )[:7] )
        base_before = unquote( h['KICAD_VERSION'] )

        # A mark: the Kictium version counts from it, and the base version does not move.
        git( repo, 'tag', '-a', 'v1.0', '-m', 'mark' )
        commit( repo, 2 )
        h, _ = versions( args.cmake, source, repo )
        expect( 'version after v1.0', unquote( h['KICTIUM_VERSION'] ), '1.0.2' )
        expect( 'major', unquote( h['KICTIUM_VERSION_MAJOR'] ), '1' )
        expect( 'minor', unquote( h['KICTIUM_VERSION_MINOR'] ), '0' )
        expect( 'build', unquote( h['KICTIUM_VERSION_BUILD'] ), '2' )
        expect( 'base after v1.0', unquote( h['KICAD_VERSION'] ).split( '-' )[0], '10.99.0' )
        expect( 'base counts from the upstream tag', unquote( h['KICAD_VERSION'] ).split( '-' )[1], '4' )
        expect( 'full string', unquote( h['KICTIUM_VERSION_FULL'] ),
                'Kictium 1.0.2 (based on KiCad %s)' % unquote( h['KICAD_VERSION'] ) )

        expect( 'base before and after the mark differ only in the count', base_before.split( '-' )[0], '10.99.0' )

        # A release tag with three components is not a mark.
        commit( repo, 1 )
        git( repo, 'tag', '-a', 'v1.0.9', '-m', 'release' )
        commit( repo, 1 )
        h, _ = versions( args.cmake, source, repo )
        expect( 'version with a release tag', unquote( h['KICTIUM_VERSION'] ), '1.0.4' )

        # A newer mark replaces it.
        git( repo, 'tag', '-a', 'v1.1', '-m', 'mark' )
        commit( repo, 3 )
        h, _ = versions( args.cmake, source, repo )
        expect( 'version after v1.1', unquote( h['KICTIUM_VERSION'] ), '1.1.3' )
        expect( 'base after v1.1', unquote( h['KICAD_VERSION'] ).split( '-' )[0], '10.99.0' )

        # No git history at all, as in a source archive.
        archive = Path( tmp ) / 'archive'
        archive.mkdir()
        h, _ = versions( args.cmake, source, archive )
        expect( 'version without git history', unquote( h['KICTIUM_VERSION'] ), '0.0.0-unknown' )

    for failure in failures:
        print( 'FAIL ' + failure )
    print( 'Kictium version test: %s' % ( 'failed' if failures else 'passed' ) )
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main() )

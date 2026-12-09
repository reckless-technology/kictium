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
"""
Say whether a change needs the builds: is it documentation or whitespace alone (#563)?

    classify-changes.py <base commit> <head commit>

Prints each changed file with its class, then build=true or build=false, which it also appends to $GITHUB_OUTPUT when
that is set.  The builds are skipped only when every changed file is one of:

  documentation  docs/, and Markdown anywhere except calc/, pcb/ and sch/, whose help text markdown2C.cmake compiles
                 into headers.  Not NOTICE or LICENSE*: cmake/KictiumNotices.cmake reads them into the installer's
                 license text, which its test checks.
  whitespace     an edit of a C, C++, Objective-C++ or CMake file that changes only the amount of whitespace and blank
                 lines (git diff -b --ignore-blank-lines finds nothing), with none of its changed lines holding a quote
                 or a backslash, no raw string literal in the file before or after, and its mode unchanged.  A quote
                 means the space may be inside a string; a backslash, a line continuation.

Python, YAML, the workflows and every data file are code: whitespace means something there.  So is anything this does
not know.  The rules err one way only, towards building.
"""

import os
import re
import subprocess
import sys


COMPILED_MARKDOWN = re.compile( r'^(calc|pcb|sch)/' )
WHITESPACE_CANDIDATE = re.compile( r'(\.(c|cc|cpp|cxx|h|hh|hpp|hxx|m|mm|cmake)|(^|/)CMakeLists\.txt)$' )
RAW_STRING = re.compile( r'R"[^(\s"]{0,16}\(' )


def git( *args ):
    return subprocess.run( [ 'git', *args ], check = True, capture_output = True ).stdout


def is_documentation_path( path ):
    if path.startswith( 'docs/' ):
        return True

    return path.endswith( '.md' ) and not COMPILED_MARKDOWN.match( path )


def file_text( commit, path ):
    return git( 'show', f'{commit}:{path}' ).decode( 'utf-8', errors = 'replace' )


def is_whitespace_edit( base, head, path ):
    if not WHITESPACE_CANDIDATE.search( path ):
        return False

    # Exit status 1: a difference beyond the amount of whitespace and blank lines
    if subprocess.run( [ 'git', 'diff', '--quiet', '-b', '--ignore-blank-lines', base, head, '--', path ] ).returncode:
        return False

    for line in git( 'diff', '-U0', base, head, '--', path ).decode( 'utf-8', errors = 'replace' ).splitlines():
        if line.startswith( ( '+++', '---' ) ) or not line.startswith( ( '+', '-' ) ):
            continue

        if '"' in line or "'" in line or '\\' in line:
            return False

    return not RAW_STRING.search( file_text( base, path ) ) and not RAW_STRING.search( file_text( head, path ) )


def classify( base, head ):
    """[ ( path, class ) ] for every file the change touches, class being documentation, whitespace or code."""
    result = []

    # --raw: ":old mode new mode old blob new blob status\tpath[\tnew path]", renames found as such
    for entry in git( 'diff', '--raw', '-z', '-M', base, head ).decode().split( '\0:' ):
        if not entry:
            continue

        fields = entry.lstrip( ':' ).split( '\0' )
        old_mode, new_mode, _, _, status = fields[0].split( ' ' )
        paths = [ p for p in fields[1:] if p ]
        path = paths[-1]

        if all( is_documentation_path( p ) for p in paths ):
            kind = 'documentation'
        elif status == 'M' and old_mode == new_mode and is_whitespace_edit( base, head, path ):
            kind = 'whitespace'
        else:
            kind = 'code'

        result.append( ( ' -> '.join( paths ), kind ) )

    return result


def main():
    if len( sys.argv ) != 3:
        sys.exit( __doc__ )

    base, head = sys.argv[1], sys.argv[2]
    files = classify( base, head )

    for path, kind in files:
        print( f'{kind:13}  {path}' )

    needs_build = not files or any( kind == 'code' for _, kind in files )
    print( f'build={str( needs_build ).lower()}' )

    if os.environ.get( 'GITHUB_OUTPUT' ):
        with open( os.environ['GITHUB_OUTPUT'], 'a' ) as output:
            output.write( f'build={str( needs_build ).lower()}\n' )


if __name__ == '__main__':
    main()

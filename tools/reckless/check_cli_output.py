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
Keep the command-line program's own writes to stdout and stderr on CliPrintf() and CliWrite() (#978).

A C stream takes the orientation of its first write, and glibc refuses every later write of the other kind with
nothing shown. wx's log target and the libraries the program loads write bytes, so a wide write of the program's
(wxFprintf, wxPrintf) after one of theirs is lost, and theirs after one of the program's. include/cli_output.h writes
bytes off Windows. This fails when a file of the program's output uses a wide write again:

  - wxFprintf, wxPrintf, wxVfprintf, wxVprintf, fwprintf, wprintf, vfwprintf, vwprintf, fputws, putwc, fputwc,
    std::wcout or std::wcerr, outside a comment.

The files are the program's own and nothing else, so the GUI is not read: kicad/cli, kicad/kicad_cli.cpp, and the two
files of common whose writes reach the program's streams, the progress reporter and the non-GUI branches of confirm.cpp.

Usage:
    check_cli_output.py              check the repository this script is in
    check_cli_output.py --self-test  check the checker on small texts
"""

import argparse
import os
import re
import sys

DIRECTORIES = ( 'kicad/cli', )
FILES = ( 'kicad/kicad_cli.cpp', 'common/cli_progress_reporter.cpp', 'common/confirm.cpp' )
EXTENSIONS = ( '.cpp', '.h' )

WIDE_WRITE = re.compile(
        r'(?<![\w:])(?:wx(?:Printf|Fprintf|Vprintf|Vfprintf)|v?f?wprintf|fputws|f?putwc)\s*\(|\bstd::w(?:cout|cerr)\b' )


def without_comments( aText ):
    """The text with its comments and the insides of its string and character literals blanked, line breaks kept so
    line numbers stay true."""
    result = []
    i = 0
    state = 'code'

    while i < len( aText ):
        character = aText[i]
        pair = aText[i:i + 2]

        if state == 'code':
            if pair == '//':
                state = 'line'
                i += 2
                continue

            if pair == '/*':
                state = 'block'
                i += 2
                continue

            if character in '"\'':
                state = character

            result.append( character )
        elif state in '"\'':
            if character == '\\':
                result.append( '  ' )
                i += 2
                continue

            if character == state or character == '\n':
                state = 'code'
                result.append( character )
            else:
                result.append( ' ' )
        elif state == 'line':
            if character == '\n':
                state = 'code'
                result.append( character )
        elif state == 'block':
            if pair == '*/':
                state = 'code'
                i += 2
                continue

            if character == '\n':
                result.append( character )

        i += 1

    return ''.join( result )


def problems_in( aName, aText ):
    """Each wide write in a file's text, as "name:line: the call"."""
    problems = []

    for number, line in enumerate( without_comments( aText ).split( '\n' ), start=1 ):
        for match in WIDE_WRITE.finditer( line ):
            call = match.group( 0 ).rstrip( '( \t' )
            problems.append( f'{aName}:{number}: {call} is a wide write; use CliPrintf() or CliWrite() (#978)' )

    return problems


def program_files( aRoot ):
    """The files of the program's output, relative to \\a aRoot, sorted."""
    names = [ name for name in FILES if os.path.isfile( os.path.join( aRoot, name ) ) ]

    for directory in DIRECTORIES:
        for folder, _, files in os.walk( os.path.join( aRoot, directory ) ):
            for file in files:
                if file.endswith( EXTENSIONS ):
                    names.append( os.path.relpath( os.path.join( folder, file ), aRoot ) )

    return sorted( names )


def check( aRoot ):
    names = program_files( aRoot )
    problems = []

    if len( names ) < 20:
        problems.append( f'only {len( names )} files of the program were found under {aRoot}' )

    for name in names:
        with open( os.path.join( aRoot, name ), encoding='utf-8' ) as file:
            problems.extend( problems_in( name, file.read() ) )

    for problem in problems:
        print( problem )

    print( f'{len( names )} files read, {len( problems )} problems' )
    return 1 if problems else 0


def self_test():
    cases = [
        ( 'a wide write to stderr', 'wxFprintf( stderr, _( "x\\n" ) );', 1 ),
        ( 'a wide write to stdout', '    wxPrintf( "%s\\n", text );', 1 ),
        ( 'a wide write with its stream on the next line', 'wxFprintf(\n        stderr, msg );', 1 ),
        ( 'the C library\'s wide writes', 'fwprintf( stderr, L"x" ); fputws( L"x", f ); vwprintf( f, a );', 3 ),
        ( 'a wide C++ stream', 'std::wcerr << text;', 1 ),
        ( 'the writer the program uses', 'CliPrintf( stderr, _( "x\\n" ) ); CliWrite( stdout, text );', 0 ),
        ( 'a byte write', 'std::fputs( text, stderr ); fprintf( stderr, "x" ); std::cout << x;', 0 ),
        ( 'a name that ends in one', 'mywxPrintf( x ); SOME::wxFprintf( x ); wxPrintfLike( x );', 0 ),
        ( 'a line comment', '// was wxFprintf( stderr, x ) before #978', 0 ),
        ( 'a block comment', '/* wxPrintf( x ),\n   wxFprintf( stderr, x ) */ CliWrite( stdout, x );', 0 ),
        ( 'a string that names one', 'CliWrite( stderr, wxS( "wxFprintf( is gone" ) );', 0 ),
        ( 'a comment inside a string is not one', 'CliWrite( f, "//" ); wxPrintf( x );', 1 ),
        ( 'a quote in a character literal', "char quote = '\"'; wxPrintf( x ); CliWrite( f, \"\\\"wxPrintf( \" );", 1 ),
    ]
    failures = 0

    for name, text, expected in cases:
        found = problems_in( 'case.cpp', text )

        if len( found ) != expected:
            failures += 1
            print( f'FAIL {name}: expected {expected} problems, found {len( found )}: {found}' )

    line = problems_in( 'case.cpp', 'int a;\n\n    wxFprintf( stderr, x );' )

    if line != [ 'case.cpp:3: wxFprintf is a wide write; use CliPrintf() or CliWrite() (#978)' ]:
        failures += 1
        print( f'FAIL the problem names its file, line and call: {line}' )

    print( f'{len( cases ) + 1} cases, {failures} failed' )
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser( description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter )
    parser.add_argument( '--self-test', action='store_true', help='check the checker on small texts' )
    arguments = parser.parse_args()

    if arguments.self_test:
        return self_test()

    return check( os.path.dirname( os.path.dirname( os.path.dirname( os.path.abspath( __file__ ) ) ) ) )


if __name__ == '__main__':
    sys.exit( main() )

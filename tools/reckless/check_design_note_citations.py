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
Keep the citations of the design note, docs/reckless/altium-style.md, by anchor (#887).

The note's sections are renumbered as it grows, so code, tests, tools and other documents cite a section by the
anchor before its heading (<a id="symbol-editor"></a>), never by its number: "Altium-style note, #symbol-editor",
"`altium-style.md#routing`". This fails when:

  - a citation names a section by number ("Altium-style note, 5.21", "`altium-style.md` 5.8", "(note 5.3)");
  - a citation names an anchor the note does not have;
  - the note has an anchor twice.

The note's own references to its sections are its business, and it is not read for citations; nor is this script,
whose examples cite badly on purpose.

Usage:
    check_design_note_citations.py              check the repository this script is in
    check_design_note_citations.py --self-test  check the checker on small texts
"""

import argparse
import os
import re
import subprocess
import sys

NOTE = 'docs/reckless/altium-style.md'
# This script, whose documentation and self-test hold citations by number and of missing anchors on purpose
CHECKER = 'tools/reckless/check_design_note_citations.py'
EXTENSIONS = ( '.cpp', '.h', '.py', '.md', '.txt', '.cmake' )

# Files that may still cite by number, each until a follow-up converts it; empty since #887
ALLOWED_BY_NUMBER = set()

ANCHOR_DEFINITION = re.compile( r'<a id="([^"]+)"></a>' )

NUMBER = r'\d+(?:\.\d+)?(?![\w.]*\w)'
# what names the note, then a section number
BY_NUMBER = re.compile( r'(?:Altium-style note|design note|(?<=\()note|(?<=, )note),? (?:section )?' + NUMBER
                        + r'|`?(?:docs/reckless/)?altium-style\.md`?,? (?:section )?' + NUMBER )
# what names the note, then one or more anchors
ANCHOR = r'#[a-z][a-z-]*'
BY_ANCHOR = re.compile( r'(?:Altium-style note|design note|(?<=\()note|(?<=, )note),? (' + ANCHOR
                        + r'(?: and ' + ANCHOR + r')*)'
                        + r'|altium-style\.md(' + ANCHOR + r')`?(?: and `?(' + ANCHOR + r'))?' )


def note_anchors( aText ):
    """The anchors the note defines, and those it defines more than once."""
    anchors = ANCHOR_DEFINITION.findall( aText )
    seen = set()
    repeated = sorted( { anchor for anchor in anchors if anchor in seen or seen.add( anchor ) } )
    return set( anchors ), repeated


def problems_in( aName, aText, aAnchors ):
    """What is wrong with the citations in one file's text, one line each."""
    problems = []

    for number, line in enumerate( aText.split( '\n' ), start = 1 ):
        if aName not in ALLOWED_BY_NUMBER:
            for match in BY_NUMBER.finditer( line ):
                problems.append( '%s:%d: cites the note by number: "%s"' % ( aName, number, match.group( 0 ) ) )

        for match in BY_ANCHOR.finditer( line ):
            cited = ' '.join( group for group in match.groups() if group )

            for anchor in re.findall( ANCHOR, cited ):
                if anchor[1:] not in aAnchors:
                    problems.append( '%s:%d: the note has no anchor %s' % ( aName, number, anchor ) )

    return problems


def check( aRoot ):
    with open( os.path.join( aRoot, NOTE ), encoding = 'utf-8' ) as handle:
        anchors, repeated = note_anchors( handle.read() )

    problems = [ '%s: the anchor %s is defined more than once' % ( NOTE, anchor ) for anchor in repeated ]
    names = subprocess.run( [ 'git', '-C', aRoot, 'ls-files' ], capture_output = True, text = True,
                            check = True ).stdout.split( '\n' )

    for name in names:
        if not name.endswith( EXTENSIONS ) or name in ( NOTE, CHECKER ):
            continue

        try:
            with open( os.path.join( aRoot, name ), encoding = 'utf-8' ) as handle:
                text = handle.read()
        except ( UnicodeDecodeError, FileNotFoundError ):
            continue

        problems += problems_in( name, text, anchors )

    for problem in problems:
        print( problem )

    print( '%d anchors in the note; %d problems' % ( len( anchors ), len( problems ) ) )
    return 1 if problems else 0


def self_test():
    anchors = { 'symbol-editor', 'routing', 'keys-by-command' }
    cases = [
        ( '// The panel (Altium-style note, #symbol-editor).', 0 ),
        ( 'see `altium-style.md#routing` and `#keys-by-command`', 0 ),
        ( '// (docs/reckless/altium-style.md#routing, step 5)', 0 ),
        ( '// the roots (note, #routing): the router', 0 ),
        ( '// See note 1: an upstream comment', 0 ),
        ( '// note 2x factor', 0 ),
        ( '// (docs/reckless/altium-style.md, #199): an issue, not a section', 0 ),
        ( '// The panel (Altium-style note, 5.21).', 1 ),
        ( '// The panel (Altium-style note 5.21).', 1 ),
        ( 'keys are bound (`altium-style.md` 5.8).', 1 ),
        ( 'per `altium-style.md` section 2, not found', 1 ),
        ( '// in-command keys win (note, 5.3)', 1 ),
        ( '// Copy and Move Component, note 5.21)', 1 ),
        ( '// (Altium-style note, #symbol-editr)', 1 ),
        ( 'see `altium-style.md#routing` and `#keys-by-comand`', 1 ),
    ]
    failures = 0

    for text, expected in cases:
        found = len( problems_in( 'case', text, anchors ) )

        if found != expected:
            print( 'self-test: %d problems where %d were expected in: %s' % ( found, expected, text ) )
            failures += 1

    if note_anchors( '<a id="a"></a> <a id="b"></a> <a id="a"></a>' )[1] != [ 'a' ]:
        print( 'self-test: an anchor defined twice was not found' )
        failures += 1

    print( 'self-test: %d cases, %d failures' % ( len( cases ) + 1, failures ) )
    return 1 if failures else 0


def main():
    parser = argparse.ArgumentParser( description = __doc__.split( '\n\n' )[0] )
    parser.add_argument( '--self-test', action = 'store_true', help = 'check the checker on small texts' )
    arguments = parser.parse_args()

    if arguments.self_test:
        return self_test()

    return check( os.path.abspath( os.path.join( os.path.dirname( __file__ ), '..', '..' ) ) )


if __name__ == '__main__':
    sys.exit( main() )

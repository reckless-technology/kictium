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
Keep the citations of the design note by anchor (#887, #925).

The design note is two files: the reference, docs/reckless/altium-style.md, which says how Kictium behaves now, and
the history, docs/reckless/altium-style-history.md, the note as it stood when it was split, frozen. Code, tests, tools
and other documents cite a section by the anchor before its heading (<a id="symbol-editor"></a>), never by its number:
"Altium-style note, #symbol-editor" and "`altium-style.md#routing`" cite the reference, and
"`altium-style-history.md#pcb-sequences`" the history. This fails when:

  - a citation names a section of either file by number ("Altium-style note, 5.21", "`altium-style.md` 5.8",
    "(note 5.3)"), on one line or across a line break;
  - a citation names an anchor the file it cites does not have (the note's forms and altium-style.md cite the
    reference; altium-style-history.md cites the history);
  - an anchor is defined twice, in one file or across the two: each has one home.

The history keeps the numbers it had, so it is not read for citations; nor is this script, whose examples cite badly
on purpose. The reference is read, so its links into the history are checked.

Usage:
    check_design_note_citations.py              check the repository this script is in
    check_design_note_citations.py --self-test  check the checker on small texts
"""

import argparse
import os
import re
import subprocess
import sys

REFERENCE = 'docs/reckless/altium-style.md'
HISTORY = 'docs/reckless/altium-style-history.md'
# This script, whose documentation and self-test hold citations by number and of missing anchors on purpose
CHECKER = 'tools/reckless/check_design_note_citations.py'
EXTENSIONS = ( '.cpp', '.h', '.py', '.md', '.txt', '.cmake', '.hotkeys', '.csv' )

# Files that may still cite by number, each until a follow-up converts it; empty since #887
ALLOWED_BY_NUMBER = set()

ANCHOR_DEFINITION = re.compile( r'<a id="([^"]+)"></a>' )

NUMBER = r'\d+(?:\.\d+)?(?![\w.]*\w)'
NOTE_WORDS = r'(?:Altium-style note|design note|(?<=\()note|(?<=, )note)'
NOTE_FILE = r'altium-style(?:-history)?\.md'
# what names the note, then a section number
BY_NUMBER = re.compile( NOTE_WORDS + r',? (?:section )?' + NUMBER
                        + r'|`?(?:docs/reckless/)?' + NOTE_FILE + r'`?,? (?:section )?' + NUMBER )
# what names the note, then one or more anchors: the note's words cite the reference, a file name the file it names
ANCHOR = r'#[a-z][a-z-]*'
BY_ANCHOR = re.compile( NOTE_WORDS + r',? (' + ANCHOR + r'(?: and ' + ANCHOR + r')*)'
                        + r'|altium-style(-history)?\.md(' + ANCHOR + r')`?(?: and `?(' + ANCHOR + r'))?' )

# What starts the continuation of a comment or a list item on its next line
CONTINUATION = re.compile( r'^\s*(?:///?|\*|#+|--)?\s*' )


def note_anchors( aText ):
    """The anchors a file defines, and those it defines more than once."""
    anchors = ANCHOR_DEFINITION.findall( aText )
    seen = set()
    repeated = sorted( { anchor for anchor in anchors if anchor in seen or seen.add( anchor ) } )
    return set( anchors ), repeated


def anchor_problems( aLine, aNumber, aName, aReferenceAnchors, aHistoryAnchors, aSpan ):
    """The citations of missing anchors in a line, those that end within \a aSpan of it."""
    problems = []

    for match in BY_ANCHOR.finditer( aLine ):
        if not aSpan( match ):
            continue

        if match.group( 1 ):
            cited, anchors, where = match.group( 1 ), aReferenceAnchors, 'the reference'
        elif match.group( 2 ):
            cited, anchors, where = ' '.join( group for group in match.groups()[2:] if group ), aHistoryAnchors, \
                                    'the history'
        else:
            cited, anchors, where = ' '.join( group for group in match.groups()[2:] if group ), aReferenceAnchors, \
                                    'the reference'

        for anchor in re.findall( ANCHOR, cited ):
            if anchor[1:] not in anchors:
                problems.append( '%s:%d: %s has no anchor %s' % ( aName, aNumber, where, anchor ) )

    return problems


def problems_in( aName, aText, aReferenceAnchors, aHistoryAnchors ):
    """What is wrong with the citations in one file's text, one line each."""
    problems = []
    lines = aText.split( '\n' )

    for index, line in enumerate( lines ):
        number = index + 1
        follower = lines[index + 1] if index + 1 < len( lines ) else ''
        # The line with the start of the next one, for a citation broken across them ("Altium-style note,\n * 5.4")
        joined = line + ' ' + CONTINUATION.sub( '', follower, count = 1 )
        is_within = lambda match: True
        is_across = lambda match: match.start() < len( line ) < match.end()

        if aName not in ALLOWED_BY_NUMBER:
            for text, span in ( ( line, is_within ), ( joined, is_across ) ):
                for match in BY_NUMBER.finditer( text ):
                    if span( match ):
                        problems.append( '%s:%d: cites the note by number: "%s"' % ( aName, number, match.group( 0 ) ) )

        problems += anchor_problems( line, number, aName, aReferenceAnchors, aHistoryAnchors, is_within )

        if follower:
            problems += anchor_problems( joined, number, aName, aReferenceAnchors, aHistoryAnchors, is_across )

    # A citation of a missing anchor that runs on to the next line is found on its own line and across the break
    return list( dict.fromkeys( problems ) )


def check( aRoot ):
    texts = {}

    for name in ( REFERENCE, HISTORY ):
        with open( os.path.join( aRoot, name ), encoding = 'utf-8' ) as handle:
            texts[name] = handle.read()

    reference_anchors, repeated = note_anchors( texts[REFERENCE] )
    history_anchors, history_repeated = note_anchors( texts[HISTORY] )
    problems = [ '%s: the anchor %s is defined more than once' % ( REFERENCE, anchor ) for anchor in repeated ]
    problems += [ '%s: the anchor %s is defined more than once' % ( HISTORY, anchor ) for anchor in history_repeated ]
    problems += [ '%s and %s both define the anchor %s' % ( REFERENCE, HISTORY, anchor )
                  for anchor in sorted( reference_anchors & history_anchors ) ]

    names = subprocess.run( [ 'git', '-C', aRoot, 'ls-files' ], capture_output = True, text = True,
                            check = True ).stdout.split( '\n' )

    for name in names:
        if not name.endswith( EXTENSIONS ) or name in ( HISTORY, CHECKER ):
            continue

        try:
            with open( os.path.join( aRoot, name ), encoding = 'utf-8' ) as handle:
                text = handle.read()
        except ( UnicodeDecodeError, FileNotFoundError ):
            continue

        problems += problems_in( name, text, reference_anchors, history_anchors )

    for problem in problems:
        print( problem )

    print( '%d anchors in the reference, %d in the history; %d problems'
           % ( len( reference_anchors ), len( history_anchors ), len( problems ) ) )
    return 1 if problems else 0


def self_test():
    reference = { 'symbol-editor', 'routing', 'keys' }
    history = { 'keys-by-command', 'studied', 'routing-history' }
    cases = [
        ( '// The panel (Altium-style note, #symbol-editor).', 0 ),
        ( 'see `altium-style.md#routing` and `#keys`', 0 ),
        ( '// (docs/reckless/altium-style.md#routing, step 5)', 0 ),
        ( '// the roots (note, #routing): the router', 0 ),
        ( '// See note 1: an upstream comment', 0 ),
        ( '// note 2x factor', 0 ),
        ( '// (docs/reckless/altium-style.md, #199): an issue, not a section', 0 ),
        ( 'the tables, `altium-style-history.md#keys-by-command` and `#studied`', 0 ),
        ( '// (altium-style.md#routing; step 5 in altium-style-history.md#routing-history)', 0 ),
        ( '// The panel (Altium-style note,\n * #symbol-editor): the rows', 0 ),
        ( '// The panel (Altium-style note, 5.21).', 1 ),
        ( '// The panel (Altium-style note 5.21).', 1 ),
        ( 'keys are bound (`altium-style.md` 5.8).', 1 ),
        ( 'per `altium-style.md` section 2, not found', 1 ),
        ( 'per `altium-style-history.md` 6.7, frozen', 1 ),
        ( '// in-command keys win (note, 5.3)', 1 ),
        ( '// Copy and Move Component, note 5.21)', 1 ),
        ( '// (Altium-style note, #symbol-editr)', 1 ),
        ( 'see `altium-style.md#routing` and `#keys-by-comand`', 1 ),
        ( '// a history-only anchor cited as the reference\'s (Altium-style note, #studied)', 1 ),
        ( 'see `altium-style.md#keys-by-command`, which only the history has', 1 ),
        ( 'see `altium-style-history.md#routing`, whose copy there is routing-history', 1 ),
        ( 'see `altium-style-history.md#nothing`', 1 ),
        ( '// The panel (Altium-style note,\n * 5.4 and 6.6, as captured)', 1 ),
        ( '// The panel (Altium-style note,\n// #symbol-editr): the rows', 1 ),
    ]
    failures = 0

    for text, expected in cases:
        found = len( problems_in( 'case', text, reference, history ) )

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

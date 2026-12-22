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
Delete the kept macOS build tree when a Homebrew formula it was built with has changed (#771).

    check_kept_tree.py --tree <build tree> <formula>...

The macOS job keeps its build tree between runs.  After an upgrade such a tree is wrong in one of two ways.  A library
that CMake cached by its versioned path (/opt/homebrew/Cellar/...) is gone, and the build stops.  One it cached by a
path that stays, such as /opt/homebrew/lib, is worse: Homebrew's headers carry the time they were packaged, not the
time they were installed, so ninja finds nothing newer than its objects and links the old ones with the new library.

So the tree holds a record of the installed version of each formula named, and of each formula those depend on, as brew
lists them.  Run before the configure, this compares the record with what is installed now.  When they differ, when
there is no record, or when Homebrew cannot be read, it deletes the tree and says why.  A tree is only kept when it is
known to match.  Then it writes the new record; when Homebrew cannot be read it writes none, so that the next run
deletes the tree too.  The compiler cache is not in the tree, so the build that follows is a short one.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


RECORD_NAME = 'homebrew-versions.json'
BREW_TIMEOUT_SECONDS = 300


class HomebrewError( Exception ):
    """Homebrew's formulas could not be read."""


def run_brew( *arguments ):
    command = ['brew', *arguments]

    try:
        result = subprocess.run( command, capture_output=True, text=True, timeout=BREW_TIMEOUT_SECONDS )
    except ( OSError, subprocess.TimeoutExpired ) as error:
        raise HomebrewError( f'{" ".join( command )}: {error}' ) from error

    if result.returncode != 0:
        raise HomebrewError( f'{" ".join( command )} failed: {result.stderr.strip()}' )

    return result.stdout.split()


def read_installed_versions( formulas ):
    """The installed version of each formula and of all it depends on: where <prefix>/opt/<formula> leads."""
    prefix = run_brew( '--prefix' )

    if len( prefix ) != 1:
        raise HomebrewError( f'brew --prefix gave {prefix}' )

    dependencies = run_brew( 'deps', '--union', '--installed', *formulas )
    versions = {}

    for formula in sorted( {*formulas, *dependencies} ):
        link = Path( prefix[0] ) / 'opt' / formula

        if not link.is_dir():
            raise HomebrewError( f'{formula} is not installed at {link}' )

        # The real path ends in Cellar/<formula>/<version>; the formula is kept too, since a name can be an alias
        versions[formula] = '/'.join( link.resolve().parts[-2:] )

    return versions


def read_record( tree ):
    """The versions the tree was built with, or None when it does not say."""
    try:
        record = json.loads( ( tree / RECORD_NAME ).read_text( encoding='utf-8' ) )
    except ( OSError, ValueError ):
        return None

    return record if isinstance( record, dict ) else None


def describe_changes( recorded, installed ):
    lines = []

    for formula in sorted( {*recorded, *installed} ):
        before = recorded.get( formula, 'not used' )
        after = installed.get( formula, 'not used' )

        if before != after:
            lines.append( f'{formula}: {before} -> {after}' )

    return lines


def delete_tree( tree ):
    # The record goes first, so that a tree left half deleted is never taken for a good one
    ( tree / RECORD_NAME ).unlink( missing_ok=True )
    shutil.rmtree( tree )


def check_tree( tree, formulas ):
    """Delete the tree unless it is known to match what is installed.  Returns True when the tree is kept."""
    installed = None

    try:
        installed = read_installed_versions( formulas )
        recorded = read_record( tree )

        if recorded is None:
            reasons = ['it has no record of the Homebrew versions it was built with']
        else:
            reasons = describe_changes( recorded, installed )
    except HomebrewError as error:
        reasons = [f'Homebrew could not be read: {error}']

    if not tree.exists():
        print( f'There is no kept build tree at {tree}' )

        if installed is None:
            print( f'  {reasons[0]}' )
    elif not reasons:
        print( f'Keeping {tree}: its {len( installed )} Homebrew formulas are unchanged' )
        return True
    else:
        print( f'Deleting {tree}:' )

        for reason in reasons:
            print( f'  {reason}' )

        delete_tree( tree )

    if installed is not None:
        tree.mkdir( parents=True )
        ( tree / RECORD_NAME ).write_text( json.dumps( installed, indent=2 ) + '\n', encoding='utf-8' )

    return False


def main():
    parser = argparse.ArgumentParser( description=__doc__.strip().splitlines()[0] )
    parser.add_argument( '--tree', required=True, help='the build tree, as an absolute path' )
    parser.add_argument( 'formulas', nargs='+', help='the Homebrew formulas the build uses' )
    arguments = parser.parse_args()

    # An unset variable in the workflow gives an empty path, which would be the current directory: the checkout
    if not os.path.isabs( arguments.tree ):
        parser.error( f'--tree must be an absolute path, not "{arguments.tree}"' )

    check_tree( Path( arguments.tree ), arguments.formulas )
    return 0


if __name__ == '__main__':
    sys.exit( main() )

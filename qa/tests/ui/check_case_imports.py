#!/usr/bin/env python3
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
"""
The UI cases import only the shared package ui_common and the harness, never another case or another module of this
directory, so that editing one case cannot break another (#856). This reads every case's and every ui_common module's
imports, without running them, and lists each import of a module of this directory other than those two.
"""

import ast
import os
import sys

HERE = os.path.dirname( os.path.abspath( __file__ ) )
ALLOWED = { 'kicad_ui_harness', 'ui_common' }


def local_modules():
    """The modules a script of this directory can import from it: its scripts, and its packages."""
    names = set()

    for entry in os.listdir( HERE ):
        path = os.path.join( HERE, entry )

        if entry.endswith( '.py' ):
            names.add( entry[:-3] )
        elif os.path.isfile( os.path.join( path, '__init__.py' ) ):
            names.add( entry )

    return names


def imported_modules( path ):
    """The top-level name of every module a file imports, with the line it is imported on."""
    with open( path, 'r', encoding = 'utf-8' ) as handle:
        tree = ast.parse( handle.read(), path )

    for node in ast.walk( tree ):
        if isinstance( node, ast.Import ):
            for alias in node.names:
                yield alias.name.split( '.' )[0], node.lineno
        elif isinstance( node, ast.ImportFrom ) and node.level == 0 and node.module:
            yield node.module.split( '.' )[0], node.lineno


def files_to_check():
    cases = [ os.path.join( HERE, entry ) for entry in os.listdir( HERE )
              if entry.startswith( 'case_' ) and entry.endswith( '.py' ) ]
    common = os.path.join( HERE, 'ui_common' )
    shared = [ os.path.join( common, entry ) for entry in os.listdir( common ) if entry.endswith( '.py' ) ]
    return sorted( cases ), sorted( shared )


def main():
    local = local_modules()
    cases, shared = files_to_check()
    problems = []

    for path in cases + shared:
        for module, line in imported_modules( path ):
            if module in local and module not in ALLOWED:
                problems.append( '%s:%d imports %s' % ( os.path.relpath( path, HERE ), line, module ) )

    if not cases or not shared:
        problems.append( 'no cases (%d) or no ui_common modules (%d) were found' % ( len( cases ), len( shared ) ) )

    for problem in problems:
        print( problem )

    print( '%d cases and %d ui_common modules read, %d imports to move into ui_common'
           % ( len( cases ), len( shared ), len( problems ) ) )
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit( main() )

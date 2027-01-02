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
Fails when the finished Kictium.app lacks what a user needs, or claims what belongs to an installed KiCad:
libraries, templates and 3D models, the simulator and its code models, identifiers of its own, and no claim to be the
first choice for any file.

Usage: check_app.py <Kictium.app>
"""

import os
import plistlib
import sys

# What has to be there, and holds at least one file with this ending
NEEDED = ( ( 'Contents/SharedSupport/symbols', '' ), ( 'Contents/SharedSupport/footprints', '.kicad_mod' ),
           ( 'Contents/SharedSupport/3dmodels', '.step' ), ( 'Contents/SharedSupport/template', '' ),
           ( 'Contents/PlugIns/sim/ngspice', '.cm' ), ( 'Contents/Frameworks', 'libngspice.0.dylib' ),
           ( 'Contents/Resources/notices', 'THIRD-PARTY-LICENSES.txt' ),
           ( 'Contents/SharedSupport/fontconfig', 'fonts.conf' ) )


def holds( directory, ending ):
    return any( name.endswith( ending ) for _, _, names in os.walk( directory ) for name in names )


def plist_problems( path, information ):
    problems = []
    identifier = information.get( 'CFBundleIdentifier', '' )

    if identifier.startswith( 'org.kicad' ):
        problems.append( '%s: has the identifier %s, which is KiCad\'s' % ( path, identifier ) )

    for document in information.get( 'CFBundleDocumentTypes', [] ):
        rank = document.get( 'LSHandlerRank' )

        if rank not in ( 'Alternate', 'None' ):
            problems.append( '%s: claims %s with rank %s' % ( path, document.get( 'CFBundleTypeName' ), rank ) )

    return problems


def check( app ):
    """( problems, number of Info.plist files read )."""
    problems = [ '%s has no %s' % ( where, ( '*' + ending ) if ending else 'file' )
                 for where, ending in NEEDED if not holds( os.path.join( app, where ), ending ) ]

    if os.path.exists( os.path.join( app, 'Contents', 'SharedSupport', 'demos' ) ):
        problems.append( 'the demos are in the application' )

    count = 0

    for directory, _, names in os.walk( app ):
        if 'Info.plist' in names and os.path.basename( directory ) == 'Contents':
            path = os.path.join( directory, 'Info.plist' )

            with open( path, 'rb' ) as handle:
                problems += plist_problems( path, plistlib.load( handle ) )

            count += 1

    return problems, count


def main():
    problems, count = check( sys.argv[ 1 ] )

    for problem in problems:
        print( problem )

    print( '%d Info.plist files, %d problems' % ( count, len( problems ) ) )
    return 1 if problems or not count else 0


if __name__ == '__main__':
    sys.exit( main() )

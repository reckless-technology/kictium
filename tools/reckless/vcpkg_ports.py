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
"""What vcpkg installed, by its own record: used by the third-party lists of the macOS and Windows packages."""

import os
import re


def vcpkg_ports( installed, triplet ):
    """( { path below the triplet's directory: port }, { port: version } ) by vcpkg's own record."""
    files, versions = {}, {}
    info = os.path.join( installed, 'vcpkg', 'info' )

    for name in sorted( os.listdir( info ) ):
        match = re.fullmatch( r'([^_]+)_(.+)_%s\.list' % re.escape( triplet ), name )

        if not match:
            continue

        versions[ match.group( 1 ) ] = match.group( 2 )

        with open( os.path.join( info, name ), encoding = 'utf-8' ) as handle:
            for line in handle:
                path = line.strip()

                if path.startswith( triplet + '/' ) and not path.endswith( '/' ):
                    files[ path[ len( triplet ) + 1: ] ] = match.group( 1 )

    return files, versions

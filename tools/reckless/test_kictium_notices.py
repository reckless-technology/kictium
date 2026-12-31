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
The notices a Kictium package carries (cmake/KictiumNotices.cmake): the generated third-party license list is not empty
and names the libraries the program is built with, the source offer names the tag and the repository, and the library
notice carries the credit, the license and the exception.

With the house fonts (--house-fonts ON) the list names each of them with its license, and the license text it points
at is the one beside the font in the tree.

Usage: test_kictium_notices.py --notices <build>/kictium-notices --source <source tree> [--house-fonts ON]
"""

import argparse
import os
import re
import subprocess
import sys

REQUIRED_COMPONENTS = ( 'wxWidgets', 'Boost', 'OpenCascade' )

# Code with no license file of its own, named by the generator with its copyright line (#568): a phrase each entry's
# heading starts with, and one its copyright line must carry.
REQUIRED_SOURCE_NOTICES = {
    '3dxware_sdk': '3Dconnexion',
    'glad (': '',
    'glad: EGL platform header': 'The Khronos Group Inc.',
    'glad: Khronos platform header': 'The Khronos Group Inc.',
    'lemon': '',
    'Sundown': 'Natacha Port',
    'planegcs': 'Konstantinos Poulios',
    'AltiumSharp': 'Original Circuit Limited',
}

# The bitmap font compiled into the OpenGL canvas: one of these, by KICAD_HOUSE_FONTS.
GAL_BITMAP_FONTS = ( 'Monaspace Xenon, as the bitmap font', 'Ubuntu Mono, as the bitmap font' )

# The fonts a build with KICAD_HOUSE_FONTS installs, each with its entry's heading and its license text.
HOUSE_FONTS = {
    'Noto Serif (house font)': 'OFL-NotoSerif.txt',
    'Monaspace Xenon (house font)': 'OFL-MonaspaceXenon.txt',
}

# What a Linux build always links besides (libs/kiplatform, libwmf, libemf2svg, 3d-viewer), found after the notices file
# is read or inside a subdirectory, so listed by a call deferred to the end of the configure (#568).
REQUIRED_LINUX_COMPONENTS = ( 'GTK', 'libsecret', 'Poppler', 'libspnav', 'libpng', 'libjpeg', 'iconv' )

# License files under thirdparty/ whose names the generator once got wrong (#568), and what each must read: a GPLv2
# text quotes the LGPL's name and the MPL 2.0 text names the GPL and "version 3", so a phrase test misreads them.
EXPECTED_LICENSE_NAMES = {
    'dxflib_qcad/LICENSE.GPLv2': 'GPL-2.0',
    'potrace/LICENSE.GPLv2': 'GPL-2.0',
    'libemf2svg/LICENSE': 'GPL-2.0',
    'libwmf/COPYING': 'LGPL-2.1',
    'rtree/LICENSE.GPLv3': 'GPL-3.0',
    'zint/LICENSE.GPLv3': 'GPL-3.0',
    'eigen/COPYING.MPL2': 'MPL-2.0',
    'expected/COPYING': 'CC0-1.0',
    'libwmf/fonts/LICENSE-SourceSans.txt': 'OFL-1.1',
    'libwmf/fonts/LICENSE-Carlito.txt': 'OFL-1.1',
    'libwmf/fonts/LICENSE-KiCadOrCADElephant.txt': 'OFL-1.1',
    'nanosvg/LICENSE.zlib': 'Zlib',
    'markdown2html/html_formatter/LICENSE.txt': 'ISC',
    'gzip-hpp/LICENSE.BSD2': 'BSD-2-Clause',
    'rapidcsv/LICENSE.BSD3': 'BSD-3-Clause',
    'pegtl/LICENSE_1_0.txt': 'BSL-1.0',
    'nlohmann_json/LICENSE.MIT': 'MIT',
}


def read( directory, name, failures ):
    path = os.path.join( directory, name )

    if not os.path.isfile( path ) or os.path.getsize( path ) == 0:
        failures.append( '%s is missing or empty' % path )
        return ''

    with open( path, encoding = 'utf-8' ) as handle:
        return handle.read()


def entries( text ):
    """Each entry of the list as ( heading, license, license text ): a heading line, then indented lines that include
    "License:" and "License text:" (and "Copyright:" where the entry gives one)."""
    found = []

    for block in re.split( r'\n\s*\n', text ):
        lines = block.strip( '\n' ).split( '\n' )
        fields = { line.strip().split( ': ', 1 )[0]: line.strip().split( ': ', 1 )[1]
                   for line in lines[1:] if line.startswith( '    ' ) and ': ' in line }

        if 'License' in fields and 'License text' in fields:
            found.append( ( lines[0], fields['License'], fields['License text'] ) )

    return found


def check_license_names( text ):
    failures = []
    by_text = { license_text.split( ',' )[0]: license for _, license, license_text in entries( text ) }

    for relative, expected in EXPECTED_LICENSE_NAMES.items():
        found = by_text.get( 'third-party/' + relative )

        if found != expected:
            failures.append( 'thirdparty/%s reads as %s, not %s' % ( relative, found, expected ) )

    for heading, license, license_text in entries( text ):
        if license == 'see the file':
            failures.append( '%s (%s) has no license name' % ( heading, license_text ) )

    return failures


def check_source_notices( text ):
    failures = []

    for heading, copyright_holder in REQUIRED_SOURCE_NOTICES.items():
        blocks = [ block for block in re.split( r'\n\s*\n', text ) if block.strip( '\n' ).startswith( heading ) ]

        if not blocks:
            failures.append( 'THIRD-PARTY-LICENSES.txt has no entry for %s' % heading )
        elif '    Copyright: ' not in blocks[0] or copyright_holder not in blocks[0]:
            failures.append( 'the entry for %s does not give the copyright of %s' % ( heading, copyright_holder ) )

    if sum( 1 for heading, _, _ in entries( text ) if heading.startswith( GAL_BITMAP_FONTS ) ) != 1:
        failures.append( 'THIRD-PARTY-LICENSES.txt does not name the one bitmap font of the OpenGL canvas' )

    return failures


def check_house_fonts( text, source, has_house_fonts ):
    failures = []
    found = { heading: ( license, license_text ) for heading, license, license_text in entries( text ) }

    for font, file_name in HOUSE_FONTS.items():
        headings = [ heading for heading in found if heading.startswith( font ) ]

        if not has_house_fonts:
            if headings:
                failures.append( '%s is listed, but KICAD_HOUSE_FONTS is OFF' % font )

            continue

        if not headings:
            failures.append( 'THIRD-PARTY-LICENSES.txt does not list the house font %s' % font )
            continue

        license, license_text = found[headings[0]]

        if license != 'OFL-1.1' or license_text.split( ',' )[0] != 'third-party/house-fonts/' + file_name:
            failures.append( '%s is listed as %s with its text at %s' % ( font, license, license_text ) )

        if not os.path.isfile( os.path.join( source, 'resources', 'fonts', 'house', file_name ) ):
            failures.append( 'the license text of %s is not in resources/fonts/house' % font )

    return failures


def check_third_party( text, source, has_sentry ):
    failures = []
    names = set( re.findall( r'^(\S.*?)(?: [0-9][^\n]*)?$', text, re.MULTILINE ) )

    required = REQUIRED_COMPONENTS

    if 'from what it found, on Linux.' in text:
        required += REQUIRED_LINUX_COMPONENTS

    for component in required:
        if not any( name.startswith( component ) for name in names ):
            failures.append( 'THIRD-PARTY-LICENSES.txt does not name %s' % component )

    # every component entry has a license and a place for its text
    entries = text.count( '    License: ' ) + text.count( '    License text: vcpkg/' )
    texts = text.count( '    License text: ' )

    if entries == 0 or texts < entries:
        failures.append( 'the list has %d licenses and %d license text places' % ( entries, texts ) )

    # sentry-native is listed exactly when it is built
    if has_sentry != ( 'third-party/sentry-native/' in text ):
        failures.append( 'sentry-native is %s, but KICAD_USE_SENTRY is %s'
                         % ( 'listed' if not has_sentry else 'not listed', 'ON' if has_sentry else 'OFF' ) )

    # the thirdparty/ directory's own licenses are all in it
    for directory, _, files in os.walk( os.path.join( source, 'thirdparty' ) ):
        if not has_sentry and os.path.join( 'thirdparty', 'sentry-native' ) in directory:
            continue

        for name in files:
            if re.match( r'(LICENSE|COPYING|COPYRIGHT)', name ) and not name.endswith( ( '.c', '.h', '.cpp' ) ):
                relative = os.path.relpath( os.path.join( directory, name ),
                                            os.path.join( source, 'thirdparty' ) ).replace( os.sep, '/' )

                if 'third-party/' + relative not in text:
                    failures.append( 'THIRD-PARTY-LICENSES.txt does not list thirdparty/%s' % relative )

    return failures


def source_reference( cmake, source, **fakes ):
    """The four lines cmake/KictiumSourceReference.cmake prints, with the git answers faked."""
    command = [ cmake, '-DSRC_PATH=' + source, '-DKICTIUM_SOURCE_URL=https://example.test/repo' ]
    command += [ '-D%s=%s' % ( name, value ) for name, value in fakes.items() ]
    command += [ '-P', os.path.join( source, 'cmake', 'KictiumSourceReference.cmake' ) ]
    result = subprocess.run( command, stdout = subprocess.PIPE, stderr = subprocess.STDOUT, text = True )
    return result.stdout.strip().splitlines()


def check_source_reference( cmake, source ):
    failures = []
    commit = 'a' * 40
    cases = (
        # on a release tag: the tag
        ( { 'KICTIUM_FAKE_EXACT_TAG': 'v1.0.3', 'KICTIUM_FAKE_COMMIT': commit },
          [ 'tag v1.0.3', 'https://example.test/repo/tree/v1.0.3',
            'https://example.test/repo/archive/refs/tags/v1.0.3.tar.gz',
            'https://example.test/repo/releases/tag/v1.0.3' ] ),
        # after a mark, on no release tag (describe says v0.1-5-g...): the exact commit
        ( { 'KICTIUM_FAKE_EXACT_TAG': '', 'KICTIUM_FAKE_COMMIT': commit },
          [ 'commit ' + commit, 'https://example.test/repo/tree/' + commit,
            'https://example.test/repo/archive/%s.tar.gz' % commit, 'https://example.test/repo/releases' ] ),
    )

    for fakes, expected in cases:
        found = source_reference( cmake, source, **fakes )

        if found != expected:
            failures.append( 'source reference for %s is %s, not %s' % ( fakes, found, expected ) )

        if any( 'untagged' in line for line in found ):
            failures.append( '"untagged" is in a source URL: %s' % found )

    return failures


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--notices', required = True )
    parser.add_argument( '--source', required = True )
    parser.add_argument( '--cmake', default = 'cmake' )
    parser.add_argument( '--sentry', default = 'OFF', help = 'the value of KICAD_USE_SENTRY' )
    parser.add_argument( '--house-fonts', default = 'OFF', help = 'the value of KICAD_HOUSE_FONTS' )
    arguments = parser.parse_args()
    failures = []

    third_party = read( arguments.notices, 'THIRD-PARTY-LICENSES.txt', failures )
    offer = read( arguments.notices, 'SOURCE-OFFER.txt', failures )
    libraries = read( arguments.notices, 'LIBRARIES-NOTICE.txt', failures )

    if third_party:
        has_sentry = arguments.sentry.upper() in ( 'ON', 'TRUE', 'YES', '1' )
        failures += check_third_party( third_party, arguments.source, has_sentry )
        failures += check_license_names( third_party )
        failures += check_source_notices( third_party )
        has_house_fonts = arguments.house_fonts.upper() in ( 'ON', 'TRUE', 'YES', '1' )
        failures += check_house_fonts( third_party, arguments.source, has_house_fonts )

    if offer:
        if '@' in offer:
            failures.append( 'SOURCE-OFFER.txt has an unreplaced @variable@' )

        archive = r'https://github\.com/reckless-technology/kictium/archive/(refs/tags/v\d+\.\d+\.\d+|[0-9a-f]{40})'

        if not re.search( archive, offer ) and 'releases' not in offer:
            failures.append( 'SOURCE-OFFER.txt does not give the source archive of a tag or a commit' )

        if re.search( r'https://\S*untagged', offer, re.IGNORECASE ):
            failures.append( 'SOURCE-OFFER.txt has "untagged" in a URL' )

        if 'section 6' not in offer:
            failures.append( 'SOURCE-OFFER.txt does not name GPLv3 section 6, under which it gives the source' )

    failures += check_source_reference( arguments.cmake, arguments.source )

    for phrase in ( 'CC-BY-SA 4.0', 'KiCad library team', 'waives article 3' ):
        if libraries and phrase not in libraries:
            failures.append( 'LIBRARIES-NOTICE.txt does not carry "%s"' % phrase )

    for failure in failures:
        print( 'FAIL: ' + failure )

    print( 'notices check: ' + ( 'FAILED' if failures else 'passed' ) )
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main() )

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
The checks test-in-container.sh holds the installed Linux packages to, beside an unmodified KiCad where they need one.
Each prints what it found, a line starting "FAIL: " for every fault, and exits 1 if there is one.

  round-trip <demo> <work>      Kictium opens a project KiCad wrote, saves its board and every sheet of its schematic,
                                and KiCad reads the saved files and exports the same positions, netlist and drill data
                                from them
  bom <project> <work>          Kictium exports the project's netlist as XML and xsltproc, which the package
                                recommends, makes a bill of materials of it that names every component
  kicad-starts <project> <work> KiCad's board and schematic editors start and show the project's files
  libraries <files> <list>      every library a program in the package needs, and every directory of fonts the package
                                carries, is in the third-party license list
  translated <mo> <msgid> <log> the log holds the catalog's translation of the message
  snapshot <out>                the files of the system, outside the places that hold no package's files
  changed <before> <after> <files>
                                between two snapshots, around an install of the package whose file listing is <files>,
                                nothing was made but the package's files and nothing changed but system caches
"""

import gettext
import json
import os
import re
import shutil
import subprocess
import sys
from xml.etree import ElementTree

sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), '..', '..', 'tools', 'reckless' ) )
import check_kictium_install as install

PROJECT = 'pic_programmer'
SUB_SHEETS = ( 'pic_sockets.kicad_sch', )


# -- KiCad -------------------------------------------------------------------------------------------------------------

def kicad_version():
    result = install.run( [ 'kicad-cli', 'version' ] )
    return result.stdout.decode().strip()


def kicad_exports( directory, out ):
    """What KiCad reads from a project's board and schematic: {name: text with the dates taken out}."""
    os.makedirs( out, exist_ok = True )
    board = os.path.join( directory, PROJECT + '.kicad_pcb' )
    schematic = os.path.join( directory, PROJECT + '.kicad_sch' )
    failures = []

    for command, output in ( ( [ 'pcb', 'export', 'pos', '--format', 'csv', '-o', os.path.join( out, 'positions' ),
                                 board ], 'positions' ),
                             ( [ 'pcb', 'export', 'drill', '-o', os.path.join( out, 'drill' ) + '/', board ],
                               'drill/%s.drl' % PROJECT ),
                             ( [ 'sch', 'export', 'netlist', '-o', os.path.join( out, 'netlist' ), schematic ],
                               'netlist' ) ):
        result = install.run( [ 'kicad-cli' ] + command )

        if result.returncode != 0 or not os.path.isfile( os.path.join( out, output ) ):
            failures.append( 'KiCad %s cannot %s %s (%d): %s' % ( kicad_version(), ' '.join( command[:3] ),
                             os.path.basename( command[-1] ), result.returncode,
                             result.stdout.decode( errors = 'replace' )[-400:] ) )

    exports = {}

    for name in ( 'positions', 'drill/%s.drl' % PROJECT, 'netlist' ):
        path = os.path.join( out, name )

        if os.path.isfile( path ):
            with open( path, encoding = 'utf-8' ) as handle:
                exports[name] = re.sub( r'(\(date "|date |CreationDate,)[^\n"]*', r'\1', handle.read() )

    return exports, failures


def file_version( path ):
    with open( path, encoding = 'utf-8' ) as handle:
        head = handle.read( 300 )

    found = re.search( r'\(version (\d+)\)\s*\(generator "(\w+)"\)\s*\(generator_version "([^"]+)"\)', head )
    return found.groups() if found else None


def round_trip( demo, work ):
    project = os.path.join( work, 'round-trip' )
    shutil.copytree( demo, project )
    files = [ os.path.join( project, PROJECT + extension ) for extension in ( '.kicad_pcb', '.kicad_sch' ) ]
    saved_files = files + [ os.path.join( project, sheet ) for sheet in SUB_SHEETS ]
    written_by_kicad = [ file_version( path ) for path in saved_files ]
    before, failures = kicad_exports( project, os.path.join( work, 'before' ) )

    if failures:
        return [ 'KiCad cannot read its own demo, so there is nothing to compare with' ] + failures

    for command, path in zip( ( [ 'pcb', 'upgrade', '--force' ], [ 'sch', 'upgrade', '--force' ] ), files ):
        result = install.run( [ 'kictium-cli' ] + command + [ path ] )

        if result.returncode != 0:
            failures.append( 'kictium-cli cannot open and save %s (%d): %s' % (
                             os.path.basename( path ), result.returncode,
                             result.stdout.decode( errors = 'replace' )[-400:] ) )

    # The sub-sheets are saved with the root, which is the one schematic given (#1316)
    for path, original in zip( saved_files, written_by_kicad ):
        saved = file_version( path )
        print( '%s: KiCad wrote version %s by %s %s, Kictium saved version %s by %s %s' % (
               ( os.path.basename( path ), ) + ( original or ( '?', '?', '?' ) ) + ( saved or ( '?', '?', '?' ) ) ) )

        if not saved or saved == original:
            failures.append( '%s was not saved by Kictium' % os.path.basename( path ) )

    after, unreadable = kicad_exports( project, os.path.join( work, 'after' ) )
    failures += unreadable

    for name, text in before.items():
        if name in after and after[name] != text:
            failures.append( 'KiCad reads %s differently from the file Kictium saved' % name )

    if not failures:
        print( 'KiCad %s reads the files Kictium saved, and finds the same %s' % ( kicad_version(),
               ', '.join( sorted( before ) ) ) )

    return failures


def kicad_starts( project, work ):
    failures = []
    home = os.environ['HOME']
    major_minor = '.'.join( kicad_version().split( '.' )[:2] )

    install.seed_settings( os.path.join( home, '.config', 'kicad', major_minor ) )

    with install.Display() as display:
        environment = install.gui_environment( home, display )

        for program, extension, title in ( ( 'pcbnew', '.kicad_pcb', 'PCB Editor' ),
                                           ( 'eeschema', '.kicad_sch', 'Schematic Editor' ) ):
            process, window, seen = install.start_and_wait(
                    [ program, os.path.join( project, PROJECT + extension ) ], environment,
                    r'^%s — %s' % ( PROJECT, title ), os.path.join( work, program + '.log' ), work )

            if window is None:
                failures.append( 'KiCad\'s %s did not come up with %s%s (windows seen: %s)' % (
                                 program, PROJECT, extension, ', '.join( sorted( seen ) ) or 'none' ) )
            else:
                print( 'KiCad %s: %s started and shows %s%s' % ( kicad_version(), program, PROJECT, extension ) )

            install.stop( process )

    return failures


# -- a bill of materials -----------------------------------------------------------------------------------------------

# Kictium ships no XSLT generator of its own: this is the smallest one a user could write.
BOM_STYLESHEET = '''<?xml version="1.0" encoding="utf-8"?>
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
  <xsl:output method="text"/>
  <xsl:template match="/">
    <xsl:for-each select="export/components/comp">
      <xsl:value-of select="@ref"/>,<xsl:value-of select="value"/><xsl:text>&#10;</xsl:text>
    </xsl:for-each>
  </xsl:template>
</xsl:stylesheet>
'''


def bill_of_materials( demo, work ):
    project = os.path.join( work, 'project' )
    shutil.copytree( demo, project )
    netlist, stylesheet, bom = ( os.path.join( work, name ) for name in ( 'netlist.xml', 'bom.xsl', 'bom.csv' ) )

    with open( stylesheet, 'w', encoding = 'utf-8' ) as handle:
        handle.write( BOM_STYLESHEET )

    result = install.run( [ 'kictium-cli', 'sch', 'export', 'netlist', '--format', 'kicadxml', '-o', netlist,
                            os.path.join( project, PROJECT + '.kicad_sch' ) ] )

    if result.returncode != 0 or not os.path.isfile( netlist ):
        return [ 'kictium-cli cannot export the XML netlist (%d): %s' % (
                 result.returncode, result.stdout.decode( errors = 'replace' )[-400:] ) ]

    if not shutil.which( 'xsltproc' ):
        return [ 'xsltproc is not installed, so no XSLT generator runs' ]

    # The command line the netlist dialog builds for an XSLT generator
    result = install.run( [ 'xsltproc', '-o', bom, stylesheet, netlist ] )

    if result.returncode != 0 or not os.path.isfile( bom ):
        return [ 'xsltproc cannot make a bill of materials (%d): %s' % (
                 result.returncode, result.stdout.decode( errors = 'replace' )[-400:] ) ]

    components = [ component.get( 'ref' ) for component in ElementTree.parse( netlist ).findall( 'components/comp' ) ]
    listed = [ line.split( ',' )[0] for line in listing( bom ) ]

    if not components or [ name for name in listed if name.strip() ] != components:
        return [ 'the bill of materials lists %d of the %d components' % ( len( listed ), len( components ) ) ]

    print( 'xsltproc made a bill of materials of %d components' % len( components ) )
    return []


# -- the third-party list ----------------------------------------------------------------------------------------------

# Loaded while the programs run, so that no binary names them: the circuit simulator and Vulkan.
LOADED_LIBRARIES = ( 'libngspice.so.0', 'libvulkan.so.1' )


def needed_libraries( files ):
    """The sonames the programs of the package listed in files need, less the package's own."""
    needed, own = set(), set()

    for relative in files:
        path = '/' + relative
        own.add( os.path.basename( path ) )

        if not os.path.isfile( path ) or os.path.islink( path ):
            continue

        with open( path, 'rb' ) as handle:
            if handle.read( 4 ) != b'\x7fELF':
                continue

        dynamic = subprocess.run( [ 'objdump', '-p', path ], stdout = subprocess.PIPE, text = True,
                                  check = True ).stdout
        needed.update( re.findall( r'^\s*NEEDED\s+(\S+)', dynamic, re.MULTILINE ) )

    return needed - own


def check_libraries( files, list_text ):
    failures = []
    listed = set( re.findall( r'^    (lib[^ ]+|ld-[^ ]+)(?: \(|$)', list_text, re.MULTILINE ) )
    needed = needed_libraries( files )

    for soname in sorted( needed ):
        if soname not in listed:
            failures.append( 'a program needs %s, which the third-party list does not name' % soname )

    for loaded in LOADED_LIBRARIES:
        if not any( name.startswith( loaded ) for name in listed ):
            failures.append( 'the programs load %s, which the third-party list does not name' % loaded )

    # every directory of fonts the package carries has an entry of its own
    for directory in sorted( { os.path.dirname( relative ) for relative in files
                               if re.search( r'\.(ttf|otf|t1|pfb)$', relative ) } ):
        entry = 'third-party/house-fonts/' if directory.endswith( '/house' ) else \
                'third-party/libwmf/fonts/' if directory.endswith( '/libwmf/fonts' ) else None

        if entry is None or entry not in list_text:
            failures.append( 'the fonts in %s have no entry in the third-party list' % directory )

    # the parts of thirdparty/ that the build compiled in each have an entry that names their license
    built = re.search( r'^Parts of thirdparty/ built into these programs: (.*)$', list_text, re.MULTILINE )

    if not built:
        failures.append( 'the third-party list does not say which parts of thirdparty/ are built in' )
    else:
        for name in built.group( 1 ).split( ', ' ):
            if not re.search( r'third-?party/%s\b' % re.escape( name ), list_text.replace( built.group( 0 ), '' ) ):
                failures.append( 'thirdparty/%s is built in and has no entry in the third-party list' % name )

    if not failures:
        print( 'the third-party list names all %d libraries the programs need, and the %s' % (
               len( needed ), 'fonts and thirdparty/ code' ) )

    return failures


# -- what installing changes -------------------------------------------------------------------------------------------

# Not part of any installation: the kernel's files, scratch space, the test's own mounts and accounts' homes (what a
# run writes in a home is check_kictium_install.py's to judge).
SNAPSHOT_SKIPS = ( '/proc', '/sys', '/dev', '/tmp', '/run', '/debs', '/repo', '/home' )

# What an install may change that is not a file of the package: the package manager's records and logs, and the caches
# that the distribution's own dpkg triggers rebuild.
INSTALL_MAY_CHANGE = re.compile( r'/var/(lib/(dpkg|apt)|cache/(apt|ldconfig|debconf|man|fontconfig)|log)/.*|'
                                 r'/etc/ld\.so\.cache|'
                                 r'/usr/share/applications/mimeinfo\.cache|'
                                 r'/usr/share/icons/hicolor/icon-theme\.cache|'
                                 r'/usr/share/mime/(?!packages/).*' )


def snapshot():
    state = {}

    for directory, subdirectories, names in os.walk( '/' ):
        subdirectories[:] = [ name for name in subdirectories
                              if os.path.join( directory, name ) not in SNAPSHOT_SKIPS ]

        for name in names + subdirectories:
            path = os.path.join( directory, name )
            status = os.lstat( path )

            if os.path.isdir( path ) and not os.path.islink( path ):
                continue

            state[path] = [ status.st_mode, status.st_uid, status.st_size, status.st_mtime_ns ]

    return state


def check_changed( before, after, files ):
    package = { '/' + relative for relative in files }
    failures = []

    for path in sorted( set( before ) | set( after ) ):
        if before.get( path ) == after.get( path ) or INSTALL_MAY_CHANGE.fullmatch( path ):
            continue

        if path in package and path not in before:
            continue

        failures.append( 'installing %s %s, which is not a file of the package' % (
                         'removed' if path not in after else 'changed' if path in before else 'made', path ) )

    made = sum( 1 for path in after if path not in before )

    if not made:
        failures.append( 'the install made no file: there is nothing to judge' )

    if not failures:
        print( 'installing made %d files, every one the package\'s, and changed nothing but system caches' % made )

    return failures


# ----------------------------------------------------------------------------------------------------------------------

def listing( path ):
    with open( path, encoding = 'utf-8' ) as handle:
        return [ line for line in handle.read().splitlines() if line ]


def check_translated( catalog, message, log ):
    """
    Whether the log holds the catalog's translation of message, which may carry a %d or %s and the text put there. In
    message, \\n stands for a new line.
    """
    message = message.replace( '\\n', '\n' )

    if not os.path.isfile( catalog ):
        return ['no catalog %s' % catalog]

    with open( catalog, 'rb' ) as stream:
        translated = gettext.GNUTranslations( stream ).gettext( message )

    if translated == message:
        return ['%s does not translate %r' % ( catalog, message )]

    pattern = '.+?'.join( re.escape( part ) for part in re.split( '%[ds]', translated.strip() ) )

    with open( log, encoding = 'utf-8', errors = 'replace' ) as stream:
        output = stream.read()

    if not re.search( pattern, output ):
        print( output )
        return ['a run did not print %r, as %s translates it' % ( translated.strip(), catalog )]

    return []


def main( arguments ):
    check = arguments[0]

    if check == 'round-trip':
        failures = round_trip( arguments[1], arguments[2] )
    elif check == 'bom':
        failures = bill_of_materials( arguments[1], arguments[2] )
    elif check == 'kicad-starts':
        failures = kicad_starts( arguments[1], arguments[2] )
    elif check == 'libraries':
        with open( arguments[2], encoding = 'utf-8' ) as handle:
            failures = check_libraries( listing( arguments[1] ), handle.read() )
    elif check == 'translated':
        failures = check_translated( arguments[1], arguments[2], arguments[3] )
    elif check == 'snapshot':
        with open( arguments[1], 'w' ) as handle:
            json.dump( snapshot(), handle )
        failures = []
    elif check == 'changed':
        with open( arguments[1] ) as first, open( arguments[2] ) as second:
            failures = check_changed( json.load( first ), json.load( second ), listing( arguments[3] ) )
    else:
        print( __doc__ )
        return 2

    for failure in failures[:40]:
        print( 'FAIL: ' + failure )

    if len( failures ) > 40:
        print( 'FAIL: ... and %d more' % ( len( failures ) - 40 ) )

    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main( sys.argv[1:] ) )

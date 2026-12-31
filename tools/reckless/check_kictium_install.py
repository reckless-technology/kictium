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
The co-install check: a Kictium package and a KiCad package installed side by side.

Both packages are installed (cmake --install) into prefixes of their own, Kictium from a build of this tree and KiCad
from an unmodified KiCad source tree built and installed the same way.  Then:

  0. the package carries the source offer, the third-party license list and the library notice; an install built with
     translations (it holds a message catalog) has them where Kictium looks, share/kictium/internat, and none in
     share/kicad;
  1. the two file sets share no path (relative to the prefix, so the same holds when both go into one /usr), and
     nothing the Kictium prefix holds is a stock KiCad program, kiface, share directory or icon name;
  2. every Kictium file type has its icon: each MIME type the package declares has a generic-icon, the icon is installed
     as a PNG at 16, 32, 48 and 128 px and as a scalable SVG in the hicolor theme, and none of KiCad's own MIME icons
     (other sizes) is left beside them;
  and no launcher takes a file type of KiCad's: each takes a type of Kictium's own, of which KiCad's is declared a
     subclass, so that an installed KiCad keeps its files (packaging/linux/test-in-container.sh asks a desktop);
  3. with --run, the Kictium install works from where it was installed: kictium-cli reports its version and exports
     from a schematic and a board (which loads the eeschema and pcbnew kiface modules by their own names), every
     program starts under a private Xvfb with a scratch home and has its kiface mapped, and each is stopped by its pid.

Usage: check_kictium_install.py --kictium-prefix <dir> [--kicad-prefix <dir>] [--run] [--run-prefix <dir>]
                                [--demo <dir>] [--list <file>]

Without --kicad-prefix, check 1 (the two packages share no path) is skipped. --run-prefix is where the programs of
check 3 are installed when that is not the prefix whose files are checked (a package installed in /usr, checked as
extracted).
--demo is a demonstration project (demos/pic_programmer) for an install whose demos are not there, as a program
package without its demos package is: they are then not asked of the prefix, and check 3 uses this one.
"""

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

# the stock file names that nothing in a Kictium package may have
STOCK_PROGRAMS = ( 'kicad', 'kicad-cli', 'eeschema', 'pcbnew', 'gerbview', 'pl_editor', 'pcb_calculator', 'bitmap2component' )


# the names Kictium's programs, kiface modules, icons and launchers had before they were given short names
LONGER_KICTIUM_NAME = re.compile( r'kictium-(eeschema|pcbnew|gerbview|pl_editor|pagelayout_editor|pcb_calculator|pcbcalculator|'
                                  r'cvpcb|bitmap2component)|kictium\.(eeschema|pcbnew|gerbview|pcbcalculator)' )


def list_files( prefix ):
    """Every file, symlink and directory under the prefix, relative to it, with a trailing / on a directory."""
    found = set()

    for directory, subdirectories, names in os.walk( prefix ):
        relative = os.path.relpath( directory, prefix )

        for name in names:
            found.add( os.path.normpath( os.path.join( relative, name ) ) )

        for name in subdirectories:
            path = os.path.join( directory, name )

            # a symlink to a directory is a file for this purpose
            if os.path.islink( path ):
                found.add( os.path.normpath( os.path.join( relative, name ) ) )
            else:
                found.add( os.path.normpath( os.path.join( relative, name ) ) + '/' )

    found.discard( './' )
    found.discard( '.' )
    return found


def check_disjoint( kictium_files, kicad_files ):
    failures = []
    shared_files = sorted( path for path in kictium_files & kicad_files if not path.endswith( '/' ) )

    for path in shared_files:
        failures.append( 'both packages install %s' % path )

    # a directory may be shared (bin/, share/, lib/) but never a directory that is a package's own: the data directory
    # under share and the library directory under lib are named for the product
    for path in sorted( kictium_files & kicad_files ):
        if path.endswith( '/' ) and re.fullmatch( r'(share|lib[^/]*|share/doc|lib[^/]*/pkgconfig)/(kicad|kictium)/', path ):
            failures.append( 'both packages install the directory %s' % path )

    return failures


def check_kictium_names( kictium_files ):
    failures = []

    for path in sorted( kictium_files ):
        parts = path.rstrip( '/' ).split( '/' )
        name = parts[-1]

        if parts[0] == 'bin' and len( parts ) == 2 and not name.startswith( ( 'kictium', '_kictium-' ) ):
            failures.append( 'bin/%s is not a kictium program' % name )

        if name in STOCK_PROGRAMS and parts[0] == 'bin':
            failures.append( '%s has the name of a KiCad program' % path )

        if LONGER_KICTIUM_NAME.search( path ):
            failures.append( '%s has a name Kictium used before the short names' % path )

        if re.fullmatch( r'_(eeschema|pcbnew|gerbview|cvpcb|pl_editor|pcb_calculator)\.kiface', name ):
            failures.append( '%s has the name of a KiCad kiface module' % path )

        if len( parts ) > 1 and parts[0] in ( 'share', 'lib', 'lib64' ) and 'kicad' in parts[1:3] \
                and parts[1] != 'doc':
            failures.append( '%s is in a KiCad directory' % path )

        if path.startswith( 'share/doc/kicad' ):
            failures.append( '%s is in KiCad\'s documentation directory' % path )

    return failures


# the MIME types a Kictium package declares an icon for, and the sizes each icon is installed at
FILE_TYPE_MIME_TYPES = (
    'application/x-kicad-project', 'application/x-kicad-schematic', 'application/x-kicad-pcb',
    'application/x-kicad-symbol', 'application/x-kicad-footprint', 'application/x-kicad-worksheet',
    'application/x-kicad-design-rules', 'application/x-kicad-project-settings', 'application/x-gerber',
    'application/x-gerber-job', 'application/x-excellon' )
FILE_ICON_SIZES = ( 16, 32, 48, 128 )


def declared_mime_icons( prefix, kictium_files ):
    """The generic-icon name of every MIME type in the installed MIME packages: {type: icon name}."""
    declared = {}

    for path in sorted( kictium_files ):
        if not re.fullmatch( r'share/mime/packages/[^/]+\.xml', path ):
            continue

        with open( os.path.join( prefix, path ), encoding = 'utf-8' ) as handle:
            text = handle.read()

        for mime_type in re.finditer( r'<mime-type type="([^"]+)">(.*?)</mime-type>', text, re.S ):
            icon = re.search( r'<generic-icon name="([^"]+)"', mime_type.group( 2 ) )

            if icon:
                declared[mime_type.group( 1 )] = icon.group( 1 )

    return declared


def check_file_icons( prefix, kictium_files ):
    failures = []
    declared = declared_mime_icons( prefix, kictium_files )

    for mime_type in FILE_TYPE_MIME_TYPES:
        name = declared.get( mime_type )

        if name is None:
            failures.append( 'the MIME type %s declares no generic-icon' % mime_type )
            continue

        wanted = [ 'share/icons/hicolor/%dx%d/mimetypes/%s.png' % ( size, size, name ) for size in FILE_ICON_SIZES ]
        wanted.append( 'share/icons/hicolor/scalable/mimetypes/%s.svg' % name )

        for path in wanted:
            if path not in kictium_files:
                failures.append( '%s (the icon of %s) is not installed' % ( path, mime_type ) )
            elif os.path.getsize( os.path.join( prefix, path ) ) == 0:
                failures.append( '%s is empty' % path )

    icon_names = set( declared.values() )

    for path in sorted( kictium_files ):
        match = re.fullmatch( r'share/icons/hicolor/([^/]+)/mimetypes/(.+)\.(png|svg)', path )

        if not match:
            continue

        size, name = match.group( 1 ), match.group( 2 )

        if name not in icon_names:
            failures.append( '%s is an icon no installed MIME type names' % path )
        elif size != 'scalable' and int( size.split( 'x' )[0] ) not in FILE_ICON_SIZES:
            failures.append( '%s is at a size Kictium does not draw (a KiCad icon left over)' % path )

    return failures


# KiCad's file types that a Kictium launcher could open. The launchers take types of Kictium's own, never these, and
# each of these is declared a subclass of one: an installed KiCad then stays the default for its files, and Kictium
# opens them where there is none (#1190).
SHARED_FILE_TYPES = (
    'application/x-kicad-project', 'application/x-kicad-schematic', 'application/x-kicad-pcb',
    'application/x-gerber', 'application/x-gerber-job', 'application/x-excellon' )

# of those, the ones shared-mime-info declares itself, by its names: a parent from Kictium comes before its own parents
# (and so before a text editor) only from a file that update-mime-database reads before freedesktop.org.xml
SYSTEM_FILE_TYPES = {
    'application/vnd.gerber': 'application/x-kictium-gerber',
    'application/x-gerber-job': 'application/x-kictium-gerber-job',
    'application/x-excellon': 'application/x-kictium-excellon' }


def check_file_associations( prefix, kictium_files ):
    failures = []
    subclasses = {}
    handled = set()
    early = {}

    for path in sorted( kictium_files ):
        if re.fullmatch( r'share/mime/packages/[^/]+\.xml', path ):
            with open( os.path.join( prefix, path ), encoding = 'utf-8' ) as handle:
                text = handle.read()

            for mime_type in re.finditer( r'<mime-type type="([^"]+)">(.*?)</mime-type>', text, re.S ):
                parents = re.findall( r'<sub-class-of type="([^"]+)"', mime_type.group( 2 ) )
                subclasses.setdefault( mime_type.group( 1 ), [] ).extend( parents )

                if os.path.basename( path ) < 'freedesktop.org.xml':
                    early.setdefault( mime_type.group( 1 ), set() ).update( parents )
        elif re.fullmatch( r'share/applications/[^/]+\.desktop', path ):
            with open( os.path.join( prefix, path ), encoding = 'utf-8' ) as handle:
                keys = dict( line.strip().split( '=', 1 ) for line in handle if '=' in line and line[0] != '#' )

            if 'MimeType' in keys:
                handled.update( name for name in keys['MimeType'].split( ';' ) if name )

                # KDE orders the programs of a type and of its parents by this; a text editor takes 9
                if int( keys.get( 'InitialPreference', '0' ) ) < 10:
                    failures.append( '%s has no InitialPreference of 10: KDE would open its files in a text editor'
                                     % path )

    for mime_type in SHARED_FILE_TYPES:
        if mime_type in handled:
            failures.append( 'a launcher takes %s, which is KiCad\'s too' % mime_type )

        own = sorted( { name for name in subclasses.get( mime_type, [] )
                        if name.startswith( 'application/x-kictium-' ) } )

        if len( own ) != 1:
            failures.append( '%s is not a subclass of one type of Kictium\'s own' % mime_type )
        elif own[0] not in subclasses:
            failures.append( '%s, a parent of %s, is not declared' % ( own[0], mime_type ) )
        elif own[0] not in handled:
            failures.append( 'no launcher takes %s, so nothing of Kictium\'s opens %s' % ( own[0], mime_type ) )

    for mime_type, parent in SYSTEM_FILE_TYPES.items():
        if parent not in early.get( mime_type, set() ):
            failures.append( '%s takes no parent from Kictium before shared-mime-info\'s: a text editor would open '
                             'it' % mime_type )

    return failures


# the notices every package carries (cmake/KictiumNotices.cmake), relative to the prefix
REQUIRED_NOTICES = (
    ( 'share/doc/kictium/SOURCE-OFFER.txt', 'the GPL source offer' ),
    ( 'share/doc/kictium/THIRD-PARTY-LICENSES.txt', 'the third-party license list' ),
    ( 'share/doc/kictium/LIBRARIES-NOTICE.txt', 'the library notice' ),
    ( 'share/doc/kictium/NOTICE', 'the modification notice' ),
    ( 'share/doc/kictium/LICENSE.GPLv3', 'the GPL text' ),
    ( 'share/doc/kictium/LICENSE.CC-BY-SA-4.0', 'the library license text' ),
    ( 'share/kictium/LIBRARIES-NOTICE.txt', 'the library notice beside the stock libraries' ),
)


def check_notices( prefix, kictium_files ):
    failures = []

    for path, description in REQUIRED_NOTICES:
        if path not in kictium_files:
            failures.append( '%s (%s) is not installed' % ( path, description ) )
        elif os.path.getsize( os.path.join( prefix, path ) ) == 0:
            failures.append( '%s (%s) is empty' % ( path, description ) )

    listing = os.path.join( prefix, 'share/doc/kictium/THIRD-PARTY-LICENSES.txt' )

    if os.path.isfile( listing ):
        with open( listing, encoding = 'utf-8' ) as handle:
            text = handle.read()

        for component in ( 'wxWidgets', 'Boost', 'OpenCascade' ):
            if component not in text:
                failures.append( 'THIRD-PARTY-LICENSES.txt does not name %s' % component )

        # every license file the list points into third-party/ is installed
        for relative in re.findall( r'License text: (third-party/\S+),', text ):
            if 'share/doc/kictium/' + relative not in kictium_files:
                failures.append( 'the list names %s, which is not installed' % relative )

    return failures


# data files that are installed by rules naming a location outside the prefix when the install is given --prefix
# (issue 283: the API schemas went to the configure-time prefix), relative to the prefix
REQUIRED_DATA = (
    ( 'share/kictium/schemas/api.v1.schema.json', 'the API schema' ),
    ( 'share/kictium/schemas/kicad-remote-provider-metadata-v1.schema.json', 'the remote provider schema' ),
    ( 'share/kictium/demos/pic_programmer/pic_programmer.kicad_pro', 'the demo projects' ),
    ( 'share/kictium/resources/images.tar.gz', 'the image archive' ),
)


def check_data_files( prefix, kictium_files, has_demos ):
    failures = []

    for path, description in REQUIRED_DATA:
        if not has_demos and path.startswith( 'share/kictium/demos/' ):
            continue

        if path not in kictium_files:
            failures.append( '%s (%s) is not installed under the prefix' % ( path, description ) )
        elif os.path.getsize( os.path.join( prefix, path ) ) == 0:
            failures.append( '%s (%s) is empty' % ( path, description ) )

    return failures


def check_translations( kictium_files ):
    """An install built without translations holds no message catalog anywhere, and passes."""
    catalogs = sorted( path for path in kictium_files if path.endswith( '.mo' ) )

    if not catalogs:
        return []

    failures = []
    misplaced = [ path for path in catalogs if path.startswith( 'share/kicad/' ) ]

    if misplaced:
        failures.append( '%d translation catalogs are in KiCad\'s directory, the first %s' % ( len( misplaced ),
                                                                                         misplaced[0] ) )

    if not any( path.startswith( 'share/kictium/internat/' ) for path in catalogs ):
        failures.append( 'the install was built with translations and has none in share/kictium/internat, where '
                         'Kictium looks for them' )

    return failures


# -- the run -----------------------------------------------------------------------------------------------------------

def run( command, **keywords ):
    return subprocess.run( command, stdout = subprocess.PIPE, stderr = subprocess.STDOUT, timeout = 600, **keywords )


def mapped_modules( pid ):
    try:
        with open( '/proc/%d/maps' % pid, 'r' ) as handle:
            return set( re.findall( r'(\S+\.(?:kiface|so[.\d]*))$', handle.read(), re.MULTILINE ) )
    except OSError:
        return set()


def check_run( prefix, work, demo_source ):
    failures = []
    bin_dir = os.path.join( prefix, 'bin' )
    home = os.path.join( work, 'home' )
    os.makedirs( home )
    environment = {
        'PATH': os.environ.get( 'PATH', '' ), 'HOME': home,
        'XDG_CONFIG_HOME': os.path.join( home, '.config' ), 'XDG_CACHE_HOME': os.path.join( home, '.cache' ),
        'XDG_DATA_HOME': os.path.join( home, '.local', 'share' ), 'LANG': 'C.UTF-8', 'LC_ALL': 'C.UTF-8',
    }

    demo = os.path.join( work, 'pic_programmer' )
    shutil.copytree( demo_source or os.path.join( prefix, 'share', 'kictium', 'demos', 'pic_programmer' ), demo )

    cli = os.path.join( bin_dir, 'kictium-cli' )
    result = run( [ cli, 'version', '--format', 'about' ], env = environment )
    text = result.stdout.decode( errors = 'replace' )

    if result.returncode != 0 or 'Kictium' not in text:
        failures.append( 'kictium-cli version failed (%d): %s' % ( result.returncode, text[:300] ) )
    else:
        print( 'kictium-cli version: ' + text.splitlines()[0] )

    # These two jobs load the schematic and the board kiface modules, by their own names, from the install
    for arguments, output in ( ( [ 'sch', 'export', 'svg', '-o', os.path.join( work, 'sch-out' ),
                                  os.path.join( demo, 'pic_programmer.kicad_sch' ) ], 'sch-out' ),
                                ( [ 'pcb', 'export', 'svg', '--layers', 'F.Cu', '-o',
                                    os.path.join( work, 'pcb.svg' ),
                                    os.path.join( demo, 'pic_programmer.kicad_pcb' ) ], 'pcb.svg' ) ):
        result = run( [ cli ] + arguments, env = environment )

        if result.returncode != 0 or not os.path.exists( os.path.join( work, output ) ):
            failures.append( 'kictium-cli %s failed (%d): %s' % ( ' '.join( arguments[:2] ), result.returncode,
                                                                   result.stdout.decode( errors = 'replace' )[-400:] ) )
        else:
            print( 'kictium-cli %s %s: ok' % ( arguments[0], arguments[1] ) )

    if shutil.which( 'Xvfb' ) is None or shutil.which( 'xdotool' ) is None:
        print( 'Xvfb or xdotool is missing: the programs were not started' )
        return failures

    # the programs, each with the kiface module it has to have loaded (the manager has none until an editor opens)
    programs = ( ( 'kictium-pcb', os.path.join( demo, 'pic_programmer.kicad_pcb' ), '_kictium-pcb.kiface' ),
                 ( 'kictium-sch', os.path.join( demo, 'pic_programmer.kicad_sch' ), '_kictium-sch.kiface' ),
                 ( 'kictium-gbr', None, '_kictium-gbr.kiface' ),
                 ( 'kictium-dws', None, '_kictium-dws.kiface' ),
                 ( 'kictium-calc', None, '_kictium-calc.kiface' ),
                 ( 'kictium', os.path.join( demo, 'pic_programmer.kicad_pro' ), None ) )

    display = ':%d' % ( 90 + os.getpid() % 100 )
    xvfb = subprocess.Popen( [ 'Xvfb', display, '-screen', '0', '1600x1000x24', '-nolisten', 'tcp' ],
                             stdout = subprocess.DEVNULL, stderr = subprocess.DEVNULL )
    environment['DISPLAY'] = display
    environment['GDK_BACKEND'] = 'x11'
    time.sleep(2)

    try:
        for program, argument, kiface in programs:
            command = [ os.path.join( bin_dir, program ) ] + ( [ argument ] if argument else [] )
            log = open( os.path.join( work, program + '.log' ), 'wb' )
            process = subprocess.Popen( command, env = environment, stdin = subprocess.DEVNULL, stdout = log,
                                        stderr = subprocess.STDOUT, cwd = work )
            deadline = time.time() + 90
            up = False

            while time.time() < deadline and process.poll() is None:
                windows = subprocess.run( [ 'xdotool', 'search', '--onlyvisible', '--pid', str( process.pid ) ],
                                          env = environment, stdout = subprocess.PIPE, stderr = subprocess.DEVNULL )

                if windows.stdout.strip() and ( kiface is None or any( kiface in m for m in mapped_modules( process.pid ) ) ):
                    up = True
                    break

                time.sleep( 1 )

            exited = process.poll()

            if exited is None:
                process.send_signal( signal.SIGTERM )

                try:
                    process.wait( 20 )
                except subprocess.TimeoutExpired:
                    process.kill()

            log.close()

            if not up:
                failures.append( '%s did not come up with a window%s (exit %s)' % (
                        program, ' and its kiface %s' % kiface if kiface else '', exited ) )
            else:
                print( '%s: started, window up%s, stopped' % ( program, ', %s loaded' % kiface if kiface else '' ) )
    finally:
        xvfb.terminate()
        xvfb.wait()

    return failures


def main():
    parser = argparse.ArgumentParser( description = __doc__ )
    parser.add_argument( '--kictium-prefix', required = True )
    parser.add_argument( '--kicad-prefix', help = 'a KiCad install, for the no-shared-path check' )
    parser.add_argument( '--run', action = 'store_true' )
    parser.add_argument( '--run-prefix', help = 'where the programs to run are installed (default: the Kictium prefix)' )
    parser.add_argument( '--demo', help = 'a demo project to use when the install has no demos' )
    parser.add_argument( '--list', help = 'write the two file lists beside this name (.kictium, .kicad)' )
    arguments = parser.parse_args()

    kictium_files = list_files( arguments.kictium_prefix )
    kicad_files = list_files( arguments.kicad_prefix ) if arguments.kicad_prefix else set()

    if arguments.list:
        for suffix, files in ( ( '.kictium', kictium_files ), ( '.kicad', kicad_files ) ):
            with open( arguments.list + suffix, 'w' ) as handle:
                handle.write( '\n'.join( sorted( files ) ) + '\n' )

    count = lambda files: sum( 1 for path in files if not path.endswith( '/' ) )
    print( 'the Kictium package has %d files, the KiCad package %d' % ( count( kictium_files ), count( kicad_files ) ) )

    failures = ( check_disjoint( kictium_files, kicad_files ) if arguments.kicad_prefix else [] ) \
        + check_translations( kictium_files ) + check_kictium_names( kictium_files ) \
        + check_notices( arguments.kictium_prefix, kictium_files ) \
        + check_data_files( arguments.kictium_prefix, kictium_files, not arguments.demo ) \
        + check_file_icons( arguments.kictium_prefix, kictium_files ) \
        + check_file_associations( arguments.kictium_prefix, kictium_files )
    print( 'files in common: %d' % len( [ p for p in kictium_files & kicad_files if not p.endswith( '/' ) ] ) )

    if arguments.run and not failures:
        work = tempfile.mkdtemp( prefix = 'kictium-install-check-' )

        try:
            failures += check_run( arguments.run_prefix or arguments.kictium_prefix, work, arguments.demo )
        finally:
            shutil.rmtree( work, ignore_errors = True )

    for failure in failures[:60]:
        print( 'FAIL: ' + failure )

    if len( failures ) > 60:
        print( '... and %d more' % ( len( failures ) - 60 ) )

    print( 'co-install check: ' + ( 'FAILED' if failures else 'passed' ) )
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit( main() )

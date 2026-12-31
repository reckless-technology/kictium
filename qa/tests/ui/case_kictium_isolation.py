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
Settings isolation: kicad-cli, and the PCB editor started and quit, run under a scratch HOME and XDG directories with
none of the KICAD_*_HOME overrides, traced with strace.  Every path they touch under the scratch tree must be a
directory of the program's own (kictium), or an ancestor of one, or the
project copy, or something the toolkits (GTK, Mesa) keep that is named for none of them.  Nothing may be named for the
other program, and nothing may be touched in the real user's directories for either.
"""

import os
import pwd
import re
import shutil
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


# What GTK, Mesa, glib and fontconfig keep under a home directory of their own accord; named for neither program
TOOLKIT_NOISE = re.compile( r'(^|/)(\.XCompose|\.Xauthority|\.Xdefaults.*|\.drirc|\.fontconfig|\.dbus|ibus|\.git|HEAD|commondir|gtk-[23]\.0|mesa_shader_cache[^/]*|dconf|fontconfig|glib-2\.0|recently-used\.xbel[^/]*|'
                            r'pango|enchant|gvfs-metadata|icons|themes|applications|mime|nvidia|libgl|'
                            r'cairo|at-spi|pulse|xdg-.*|user-dirs\..*|trashinfo|Trash|\.X11-unix)(/|$)' )




def traced_paths( trace_file ):
    """Every absolute path named in an strace -f -e trace=%file log, and whether the call can create or write."""
    pattern = re.compile( r'"((?:[^"\\]|\\.)*)"' )
    found = set()

    with open( trace_file, 'r', errors = 'replace' ) as handle:
        for line in handle:
            for match in pattern.finditer( line.split( ' = ' )[0] ):
                text = match.group( 1 )

                if text.startswith( '/' ):
                    found.add( os.path.normpath( text ) )

    return found


def traced_child( tracer, executable ):
    """The process id of the program which the tracer runs, or None before it has started."""
    with open( '/proc/%d/task/%d/children' % ( tracer, tracer ), 'r' ) as handle:
        children = [ int( child ) for child in handle.read().split() ]

    for child in children:
        try:
            if os.path.samefile( '/proc/%d/exe' % child, executable ):
                return child
        except OSError:
            pass

    return None


def is_inside( path, directory ):
    return path == directory or path.startswith( directory + os.sep )


def is_ancestor( path, directory ):
    return directory.startswith( path.rstrip( os.sep ) + os.sep )


class ISOLATION_RUN:
    def __init__( self, session ):
        self.session = session
        self.own = 'kictium'
        self.other = 'kicad'

        self.root = os.path.realpath( session.work_dir )
        self.home = os.path.join( self.root, 'home' )
        self.config = os.path.join( self.home, '.config' )
        self.data = os.path.join( self.home, '.local', 'share' )
        self.cache = os.path.join( self.home, '.cache' )
        self.temp = os.path.join( self.root, 'tmp' )
        self.runtime = os.path.join( self.root, 'run' )
        self.project = os.path.join( self.root, 'project' )

        for path in ( self.home, self.config, self.data, self.cache, self.temp, self.runtime ):
            os.makedirs( path, exist_ok = True )

        # the program's own places
        self.allowed = [ os.path.join( self.config, self.own ), os.path.join( self.data, self.own ),
                         os.path.join( self.cache, self.own ), os.path.join( self.temp, self.own ),
                         self.project ]

        env = session.env

        # The install-prefix guesses of the library search read "<PATH entry>/../share/kicad", so a PATH entry in the real
        # home (~/.local/bin) would look at an installed KiCad's user files, which is not what is under test here
        real_home = pwd.getpwuid( os.getuid() ).pw_dir
        env['PATH'] = os.pathsep.join( entry for entry in env.get( 'PATH', '' ).split( os.pathsep )
                                       if not entry.startswith( real_home + os.sep ) )

        # none of the overrides: the default places are what is under test
        for name in ( 'KICAD_CONFIG_HOME', 'KICAD_DOCUMENTS_HOME', 'KICAD_CACHE_HOME', 'KICAD_USER_TEMPLATE_DIR' ):
            env.pop( name, None )

        env.update( { 'HOME': self.home, 'XDG_CONFIG_HOME': self.config, 'XDG_DATA_HOME': self.data,
                      'XDG_CACHE_HOME': self.cache, 'XDG_RUNTIME_DIR': self.runtime, 'TMPDIR': self.temp,
                      # no session bus, and none auto-launched: a dbus-daemon started by the editor outlives it, and
                      # strace -f would wait for it
                      'DBUS_SESSION_BUS_ADDRESS': 'unix:path=' + os.path.join( self.runtime, 'no-bus' ) } )

        # Settings for the editor to start on without the first-run wizard, in the program's own directory
        session.config_home = os.path.join( self.config, self.own )

    def trace( self, name, command, timeout = 120 ):
        trace_file = os.path.join( self.root, name + '.strace' )
        full = [ 'strace', '-f', '-qq', '--kill-on-exit', '-e', 'trace=%file', '-o', trace_file ] + command
        return trace_file, full

    def check( self, trace_file, label ):
        session = self.session
        real_home = pwd.getpwuid( os.getuid() ).pw_dir
        paths = traced_paths( trace_file )
        session.check( len( paths ) > 100, '%s: the trace holds only %d paths, strace did not follow the program'
                       % ( label, len( paths ) ) )

        problems = []
        under_scratch = 0

        for path in sorted( paths ):
            if is_inside( path, self.root ):
                under_scratch += 1
                relative = os.path.relpath( path, self.root )

                if any( is_inside( path, directory ) for directory in self.allowed ):
                    # inside the program's own directory: the files in it keep KiCad's names (kicad_common.json)
                    continue

                # wxWidgets looks for a legacy ~/.<program name> configuration file; the program name is renamed in
                # step 4 of the plan. Looking is allowed, a file being there afterwards is not (check_listing).
                if re.fullmatch( r'home/\.(kictium|kicad)(-cli|-pcb|-sch)?', relative ) and not os.path.lexists( path ):
                    continue

                if any( is_ancestor( path, directory ) for directory in self.allowed ):
                    continue

                if path in ( self.home, self.config, self.data, self.cache, self.temp, self.runtime ):
                    continue

                # the harness's own fontconfig file, written before the program starts (kicad_ui_harness.py)
                if path == os.path.join( self.root, 'fonts.conf' ):
                    continue

                if re.search( r'kic', relative, re.IGNORECASE ):
                    problems.append( 'outside the program\'s own directories: ' + relative )
                elif os.path.lexists( path ) and not TOOLKIT_NOISE.search( relative ):
                    # a toolkit's probe of a place that is not there (icon themes, fonts) is nothing; a file that was
                    # made, and is not the program's own or a known toolkit's, is listed
                    problems.append( 'made, and not a known toolkit file and not the program\'s own: ' + relative )

            elif is_inside( path, real_home ):
                relative = os.path.relpath( path, real_home )

                # the real user's own settings, caches and data must never be looked at, for either program
                if re.match( r'(\.config|\.local/share|\.cache|\.kicad|\.var/app)(/|$)', relative ) \
                        and re.search( r'kic', relative, re.IGNORECASE ):
                    problems.append( 'the real home: ' + relative )
                elif relative in ( 'Documents/kicad', 'Documents/KiCad', 'Documents/kictium', 'Documents/Kictium' ):
                    problems.append( 'the real home: ' + relative )

            elif re.match( r'/tmp/(kicad|kictium)(/|$)', path ):
                problems.append( 'the shared /tmp: ' + path )

        session.check( under_scratch > 5, '%s: only %d paths under the scratch tree were traced' % ( label, under_scratch ) )

        if problems:
            kept = os.path.join( session.output_dir, 'kictium-isolation-%s.strace' % label.replace( ' ', '-' ) )
            shutil.copyfile( trace_file, kept )
            raise harness.CaseFailure( '%s touched files outside its own directories (trace kept at %s):\n  %s'
                                       % ( label, kept, '\n  '.join( problems[:40] ) ) )

        return paths

    def check_listing( self, label ):
        """What exists under the scratch tree afterwards, by name: the same rule as the trace, as a second witness."""
        problems = []
        found_own = set()

        for directory, names, files in os.walk( self.root ):
            for name in names + files:
                path = os.path.join( directory, name )

                if is_inside( path, self.project ) or any( is_inside( path, own ) for own in self.allowed ):
                    continue

                relative = os.path.relpath( path, self.root )

                if re.search( r'kic', name, re.IGNORECASE ) and not re.search( r'\.strace$', name ) \
                        and not os.path.dirname( path ) == self.root:
                    problems.append( relative )

        for own in self.allowed[:3]:
            if os.path.isdir( own ):
                found_own.add( own )

        self.session.check( not problems, '%s left files named for a program outside its directories: %s'
                            % ( label, ', '.join( problems[:20] ) ) )
        return found_own


def case( session, arguments ):
    run = ISOLATION_RUN( session )
    version = session._version_directory()
    print( 'the program\'s directories are named %s' % run.own )

    # 1. kicad-cli version
    cli = os.path.join( session.build_dir, 'kicad', harness.program_name( session.build_dir, 'kicad-cli' ) )

    if not os.access( cli, os.X_OK ):
        raise harness.Skip( 'kicad-cli is not built in ' + session.build_dir )

    trace_file, command = run.trace( 'cli', [ cli, 'version' ] )
    result = subprocess.run( command, env = session.env, stdin = subprocess.DEVNULL, stdout = subprocess.PIPE,
                             stderr = subprocess.STDOUT, timeout = 120 )
    session.check( result.returncode == 0, 'kicad-cli version failed: ' + result.stdout.decode( errors = 'replace' ) )
    run.check( trace_file, 'kicad-cli' )
    print( 'kicad-cli version: ' + result.stdout.decode( errors = 'replace' ).strip().replace( '\n', ' | ' ) )

    # the settings directory is there, in the program's own place and under the base version
    session.check( os.path.isdir( os.path.join( run.config, run.own, version ) ),
                   'kicad-cli did not make its settings directory %s/%s' % ( run.own, version ) )

    # 2. the PCB editor started and quit
    session.write_settings( editor = 'pcb' )
    session.check( session.settings_directory == os.path.join( run.config, run.own, version ),
                   'the settings were written to %s' % session.settings_directory )

    executable = os.path.join( session.build_dir, 'pcb', harness.program_name( session.build_dir, 'pcb' ) )

    if not os.access( executable, os.X_OK ):
        raise harness.Skip( 'the PCB editor is not built in ' + session.build_dir )

    session.project_directory = os.path.join( run.project, session.demo )
    os.makedirs( run.project, exist_ok = True )
    shutil.copytree( os.path.join( session.source_dir, 'demos', session.demo ), session.project_directory )
    project_file = os.path.join( session.project_directory, 'pic_programmer.kicad_pcb' )

    trace_file, command = run.trace( 'pcb', [ executable, project_file ] )
    log = open( os.path.join( session.log_dir, 'pcb.log' ), 'wb' )
    # strace's --kill-on-exit takes the editor with it, so strace dying with the harness is enough
    session.editor = subprocess.Popen( command, env = session.env, stdin = subprocess.DEVNULL, stdout = log,
                                       stderr = subprocess.STDOUT, cwd = session.project_directory,
                                       preexec_fn = harness.die_with_harness() )
    session.editor_log = log.name
    session.traced_editor_pid = harness.wait_for( lambda: traced_child( session.editor.pid, executable ), 60,
                                                  'strace to start the PCB editor' )
    session.window_id = harness.wait_for( lambda: session._find_main_window( r'PCB Editor' ), 180, 'the PCB editor' )
    session.wait_idle()

    # close the old-format bar and put the pointer on the canvas, as the other cases do, so the key goes to the editor
    session.close_infobar( 'pcb' )
    session.move( *session.position( 'pcb', 'canvas_center' ) )
    session.key( 'ctrl+shift+q' )
    try:
        harness.wait_for( lambda: session.editor.poll() is not None, 90, 'the PCB editor to quit' )
    except harness.CaseFailure:
        print( 'windows: %r, title %r' % ( session.mapped_windows(), session.window_title() ) )
        session.capture( 'quit-timeout' )
        raise
    run.check( trace_file, 'pcb' )
    found = run.check_listing( 'the run' )

    session.check( os.path.join( run.config, run.own ) in found, 'no settings directory of its own was left' )
    print( 'the program\'s directories after the run: ' + ', '.join( sorted( os.path.relpath( d, run.root ) for d in found ) ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'kictium-isolation' ) )

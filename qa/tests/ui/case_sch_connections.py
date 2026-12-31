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
Editing in the schematic editor must not break connections or take items off the grid (#1193): mirroring and rotating a
group, rotating about the middle of a grid edge, aligning a wire with a name in its middle, and changing the type of a
label on a pin.  Each scenario edits a sheet of the sch_connections project, saves it, reads the netlist and the file,
then undoes (the file must be the one that was there) and redoes.
"""

import difflib
import os
import re
import shutil
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen pixels of a point of the sheet, in millimeters, zoomed to fit
SCALE = 3.27
ORIGIN = ( 263, 157 )

GRID = 1.27


def screen( x, y ):
    return ( round( ORIGIN[0] + x * SCALE ), round( ORIGIN[1] + y * SCALE ) )


def read( path ):
    with open( path, 'r' ) as handle:
        return handle.read()


def cli( session, *arguments ):
    program = os.path.join( session.build_dir, 'kicad', harness.program_name( session.build_dir, 'kicad-cli' ) )
    result = subprocess.run( [program] + list( arguments ), env = session.env, capture_output = True, text = True,
                             timeout = 60 )
    session.check( result.returncode == 0, 'the command line failed: %s%s' % ( result.stdout, result.stderr ) )


def nets( session, path ):
    """The connections of a saved sheet: each net with a name or two pins, as (name, its pins)."""
    output = os.path.join( session.work_dir, 'connections.net' )
    cli( session, 'sch', 'export', 'netlist', '-o', output, path )
    found = set()

    for block in re.split( r'\(net\s+\(code', read( output ) )[1:]:
        name = re.search( r'\(name\s+"([^"]*)"\)', block ).group( 1 )
        pins = frozenset( '%s.%s' % pin for pin in
                          re.findall( r'\(ref\s+"([^"]*)"\)\s*\(pin\s+"([^"]*)"\)', block ) )

        if name.startswith( 'unconnected-' ):
            continue

        # A generated name says nothing about the connections
        found.add( ( '' if name.startswith( 'Net-(' ) else name, pins ) )

    return found


def save( session, is_expected_modified = True ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    session.wait_idle()
    return read( session.project_path )


def settled( text ):
    """A saved sheet without the line which only the editor's writer adds."""
    return text.replace( '\t(embedded_fonts no)\n', '' )


def changes( before, after ):
    return ''.join( difflib.unified_diff( before.splitlines( True ), after.splitlines( True ), n = 2 ) )


def edit( session, check, keys, select ):
    """Select, press the command's key, check the saved sheet, then undo to the file that was there and redo."""
    # The sheet as the writer formats it, made in a copy of the project so the instances keep their project's name
    original_directory = os.path.join( session.work_dir, 'original' )
    shutil.copytree( session.project_directory, original_directory )
    original = os.path.join( original_directory, os.path.basename( session.project_path ) )
    shutil.copy( os.path.join( original_directory, 'sch_connections.kicad_pro' ),
                 os.path.splitext( original )[0] + '.kicad_pro' )
    cli( session, 'sch', 'upgrade', '--force', original )
    select()
    session.wait_idle()
    session.key( keys )
    session.wait_idle()
    session.wait_title( r'^\*' )
    session.key( 'Escape' )
    session.wait_idle()
    edited = save( session )
    print( edited )
    check( session, edited )
    session.key( 'ctrl+z' )
    session.wait_idle()
    undone = save( session )
    session.check( settled( undone ) == settled( read( original ) ),
                   'undo did not give back the file that was there:\n%s' % changes( read( original ), undone ) )
    session.key( 'ctrl+y' )
    session.wait_idle()
    redone = save( session )
    session.check( redone == edited, 'redo did not give back the edit:\n%s' % changes( edited, redone ) )


def select_at( session, x, y ):
    def select():
        session.click( *screen( x, y ) )

    return select


def select_all( session ):
    def select():
        session.key( 'ctrl+a' )

    return select


def mirror_joins( session ):
    def check( session, text ):
        found = nets( session, session.project_path )
        session.check( ( '/SIG', frozenset( { 'R1.1' } ) ) in found,
                       'the mirrored wire did not join the wire it ends on: %s' % sorted( found ) )
        session.check( re.search( r'\(junction\s*\(at 127 101\.6\)', text ),
                       'no junction where the mirrored wire ends on the other' )

    edit( session, check, 'F7', select_at( session, 139.7, 108 ) )


def turn_trims( session ):
    def check( session, text ):
        found = { pins for _, pins in nets( session, session.project_path ) }
        session.check( len( found ) == 2 and all( len( pins ) == 2 and 'R2' in str( sorted( pins ) ) for pins in found ),
                       'the turned resistor is shorted by the wire it was turned onto: %s' % sorted( map( sorted, found ) ) )

    edit( session, check, 'F6', select_at( session, 127, 100 ) )


def sheet_no_connect( session ):
    def check( session, text ):
        pin = re.search( r'\(pin "P" input\s*\(at ([-\d.]+ [-\d.]+)', text ).group( 1 )
        marker = re.search( r'\(no_connect\s*\(at ([-\d.]+ [-\d.]+)\)', text )
        session.check( marker and marker.group( 1 ) == pin,
                       'the no-connect stayed behind: the pin is at %s, the marker at %s'
                       % ( pin, marker.group( 1 ) if marker else None ) )

    edit( session, check, session.command_key, select_at( session, 108, 78 ) )


def on_grid( session, text ):
    values = [ float( value ) for pair in re.findall( r'\(xy ([-\d.]+) ([-\d.]+)\)', text ) for value in pair ]
    off = sorted( { value for value in values if abs( value / GRID - round( value / GRID ) ) > 1e-6 } )
    session.check( values and not off, 'the wires left the grid: %s' % off )


def mirror_grid_group( session ):
    edit( session, on_grid, 'F10', select_at( session, 102.2, 101.6 ) )


def turn_grid( session ):
    edit( session, on_grid, 'F6', select_all( session ) )


def turn_grid_group( session ):
    edit( session, on_grid, 'F6', select_at( session, 102.2, 101.6 ) )


def align_label( session ):
    def check( session, text ):
        found = nets( session, session.project_path )
        session.check( ( '/SIG', frozenset( { 'R1.1' } ) ) in found,
                       'the name came off its wire: %s' % sorted( found ) )

    edit( session, check, 'F8', select_at( session, 108, 101.8 ) )


def pin_label( session ):
    def check( session, text ):
        found = re.search( r'\(label "SIG"\s*\(at ([-\d.]+) ([-\d.]+) ([-\d.]+)\).*?\(justify ([a-z ]+)\)', text,
                           re.DOTALL )
        session.check( found and found.groups() == ( '101.6', '101.6', '180', 'right bottom' ),
                       'the label on the pin did not keep its place and direction: %s'
                       % str( found and found.groups() ) )

    edit( session, check, 'F9', select_at( session, 98, 100.8 ) )


SCENARIOS = {
    'mirror_joins': ( mirror_joins, 'mirror_joins', None ),
    'turn_trims': ( turn_trims, 'turn_trims', None ),
    'turn_trims_mirrored': ( turn_trims, 'turn_trims_mirrored', None ),
    'sheet_turn_no_connect': ( sheet_no_connect, 'sheet_no_connect', 'F6' ),
    'sheet_mirror_no_connect': ( sheet_no_connect, 'sheet_no_connect', 'F7' ),
    'turn_grid': ( turn_grid, 'turn_grid', None ),
    'turn_grid_group': ( turn_grid_group, 'turn_grid_group', None ),
    'turn_grid_coarse': ( turn_grid, 'turn_grid', None ),
    'mirror_grid_group': ( mirror_grid_group, 'mirror_grid_group', None ),
    'align_label': ( align_label, 'align_label', None ),
    'pin_label': ( pin_label, 'pin_label', None ),
}


def extra_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    scenario, sheet, session.command_key = SCENARIOS[arguments.scenario]
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'sch.InteractiveEdit.rotateCCW\tF6\nsch.InteractiveEdit.mirrorV\tF7\nsch.AlignToGrid\tF8\n'
                      'sch.InteractiveEdit.toLabel\tF9\nsch.InteractiveEdit.mirrorH\tF10\n' )

    # A grid the user has set: 100 mils, the first of the list, in place of the 50 mils the other scenarios have
    settings = { 'window': { 'grid': { 'last_size': 0 } } } if arguments.scenario == 'turn_grid_coarse' else None

    session.start_editor( 'sch', is_infobar_shown = False, project_file = sheet + '.kicad_sch',
                          extra_editor = settings )
    scenario( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_connections', extra_arguments, demo = 'sch_connections' ) )

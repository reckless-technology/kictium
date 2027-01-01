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
Editing in the schematic and symbol editors must leave alone what was not edited (#1193): the symbol fields table opened
on the schematic's copy of a symbol still saves the library's, a datasheet embedded from the table reaches the library
only on Apply, a justification set for all texts stays through a rotate and leaves the user on the same sheet,
turning or mirroring several pins keeps them on grid, and Save All writes the schematic's copy back (#1142).  All run on
the sch_edits project.
"""

import difflib
import os
import re
import shutil
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

GRID = 1.27

# The symbols on the sheet zoomed to fit, each as the corners of a box dragged round it
SYMBOL_R1 = ( 570, 455, 670, 520 )
SYMBOL_R2 = ( 740, 460, 830, 520 )

# In the symbol fields table: the datasheet of symbol R, the button of its editor, and the buttons of the dialog
DATASHEET_CELL = ( 775, 311 )
DATASHEET_BUTTON = ( 815, 311 )
TABLE_OK = ( 1541, 833 )
TABLE_CANCEL = ( 1449, 834 )
DISCARD_CHANGES = ( 617, 541 )

# The symbol editor's tab strip: the rows just above its canvas, from the canvas's left edge
TAB_STRIP_HEIGHT = 32
TAB_STRIP_WIDTH = 240


def read( path ):
    with open( path, 'r' ) as handle:
        return handle.read()


def library( session ):
    return read( os.path.join( session.project_directory, 'T.kicad_sym' ) )


def symbol_block( text, name ):
    """One symbol of a saved library."""
    blocks = re.split( r'\n\t\(symbol ', text )
    return next( block for block in blocks if block.startswith( '"%s"' % name ) )


def property_value( block, name ):
    return re.search( r'\(property "%s" "([^"]*)"' % name, block ).group( 1 )


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )
    session.wait_idle()


def open_symbol_editor( session, box, keys ):
    """Select the symbol in the box and open it: ctrl+e for the schematic's copy, ctrl+shift+e for the library's."""
    session.drag( *box )
    session.wait_idle()
    session.key( keys )
    window = session.wait_for_window( r'Symbol Editor', 90 )
    session._run( [ 'xdotool', 'windowsize', str( window ), '1600', '1000' ] )
    session._run( [ 'xdotool', 'windowmove', str( window ), '0', '0' ] )
    session.window_id = window
    session.raise_window( window )
    session.wait_idle()
    # Takes the focus
    session.click( 700, 160 )
    session.wait_idle()


def open_table( session ):
    session.key( 'F7' )
    session.wait_for_window( r'Symbol Fields Table', 60 )
    session.wait_idle()


def set_datasheet( session, key ):
    session.click( *DATASHEET_CELL )
    session.key( key, 'Return' )
    session.wait_idle()
    session.click( *TABLE_OK )
    session.wait_idle()


def embed_datasheet( session ):
    """Embed a file with the button of the datasheet cell."""
    path = os.path.join( session.project_directory, 'datasheet.pdf' )

    with open( path, 'w' ) as handle:
        handle.write( 'a datasheet' )

    open_table( session )
    session.click( *DATASHEET_CELL )
    session.wait_idle()
    session.click( *DATASHEET_BUTTON )
    session.wait_for_window( r'Open file', 60 )
    session.wait_idle()
    session._run( [ 'xdotool', 'type', '--delay', '20', path ] )
    session.key( 'Return' )
    session.wait_idle()


def table_from_schematic_copy( session ):
    open_symbol_editor( session, SYMBOL_R1, 'ctrl+e' )
    open_table( session )
    set_datasheet( session, 'x' )
    # Opening the library's symbol and saving writes what the table changed
    session.double_click( 40, 187 )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()
    block = symbol_block( library( session ), 'R' )
    session.check( property_value( block, 'Datasheet' ) == 'x',
                   'the datasheet set in the table did not reach the library: %r'
                   % property_value( block, 'Datasheet' ) )


def table_embed_discarded( session ):
    open_symbol_editor( session, SYMBOL_R1, 'ctrl+shift+e' )
    embed_datasheet( session )
    session.click( *TABLE_CANCEL )
    session.wait_idle()
    session.click( *DISCARD_CHANGES )
    session.wait_idle()
    # Another change to the same symbol, so that it is saved
    open_table( session )
    set_datasheet( session, 'x' )
    session.key( 'ctrl+s' )
    session.wait_idle()
    text = library( session )
    session.check( property_value( symbol_block( text, 'R' ), 'Datasheet' ) == 'x', 'the library was not saved' )
    session.check( 'embedded_files' not in text and 'datasheet.pdf' not in text,
                   'the file embedded and then discarded is in the library' )


def table_embed_applied( session ):
    open_symbol_editor( session, SYMBOL_R1, 'ctrl+shift+e' )
    embed_datasheet( session )
    session.click( *TABLE_OK )
    session.wait_idle()
    session.key( 'ctrl+s' )
    session.wait_idle()
    block = symbol_block( library( session ), 'R' )
    session.check( property_value( block, 'Datasheet' ) == 'kicad-embed://datasheet.pdf'
                   and '(name datasheet.pdf)' in block.replace( '"', '' ),
                   'the embedded datasheet is not in its symbol:\n%s' % block[:3000] )


def settled( text ):
    """A saved sheet without the line which only the editor's writer adds."""
    return text.replace( '\t(embedded_fonts no)\n', '' )


def reference( text ):
    """R1 on a saved sheet: whether its fields are placed automatically, and the justification of its reference."""
    block = text[text.index( '(lib_id "T:R")' ):]
    block = block[:block.index( '(property "Value"' )]
    found = re.search( r'\(justify ([a-z ]+)\)', block )
    return '(fields_autoplaced yes)' in block, found.group( 1 ) if found else None


def justify_then_turn( session ):
    original_directory = os.path.join( session.work_dir, 'original' )
    shutil.copytree( session.project_directory, original_directory )
    original = os.path.join( original_directory, 'sch_edits.kicad_sch' )
    program = os.path.join( session.build_dir, 'kicad', harness.program_name( session.build_dir, 'kicad-cli' ) )
    subprocess.run( [ program, 'sch', 'upgrade', '--force', original ], env = session.env, check = True,
                    capture_output = True, timeout = 60 )

    session.key( 'F6' )
    session.wait_for_window( r'Edit Text and Graphic', 60 )
    session.wait_idle()
    session.click( 490, 119 )       # reference designators
    session.click( 490, 474 )       # schematic text, which the other sheet has
    session.click( 660, 579 )       # text size
    session.key( 'ctrl+a', '1', '0', '0' )
    session.click( 660, 677 )       # horizontal alignment
    session.wait_idle()
    session.click( 595, 649 )       # right
    session.wait_idle()
    session.click( 1076, 899 )      # OK
    session.wait_title( r'^\*' )
    session.wait_idle()
    title = session.window_title()
    session.check( 'child' not in title.lower(), 'the window is titled after another sheet: %s' % title )

    session.drag( *SYMBOL_R1 )
    session.wait_idle()
    session.key( 'F8' )
    session.wait_idle()
    session.key( 'Escape' )
    session.wait_idle()
    save( session )
    turned = read( session.project_path )
    session.check( '(at 101.6 101.6 90)' in turned, 'the symbol did not turn' )
    session.check( reference( turned ) == ( False, 'right' ),
                   'the turn undid the justification (autoplaced, justify): %s' % str( reference( turned ) ) )

    session.key( 'ctrl+z', 'ctrl+z' )
    session.wait_idle()
    save( session )
    undone = read( session.project_path )
    session.check( settled( undone ) == settled( read( original ) ),
                   'undo did not give back the file that was there:\n%s'
                   % ''.join( difflib.unified_diff( read( original ).splitlines( True ), undone.splitlines( True ) ) ) )
    session.key( 'ctrl+y', 'ctrl+y' )
    session.wait_idle()
    save( session )
    session.check( read( session.project_path ) == turned, 'redo did not give back the edit' )


def pins( session ):
    """Where the pins of symbol G are in the saved library."""
    block = symbol_block( library( session ), 'G' )
    found = re.findall( r'\(pin passive line\s*\(at ([-\d.]+) ([-\d.]+) [-\d.]+\)', block )
    return sorted( ( float( x ), float( y ) ) for x, y in found )


def pins_on_grid( keys, reverse_keys ):
    """Edit all of symbol G, then undo, redo, and edit it back, which must not leave it walked to another place."""
    def scenario( session ):
        open_symbol_editor( session, SYMBOL_R2, 'ctrl+shift+e' )
        before = pins( session )
        session.key( 'ctrl+a' )
        session.wait_idle()
        session.key( keys )
        session.wait_idle()
        session.key( 'ctrl+s' )
        session.wait_idle()
        after = pins( session )
        off = [ pin for pin in after for value in pin if abs( value / GRID - round( value / GRID ) ) > 1e-6 ]
        session.check( after != before and len( after ) == 2 and not off, 'the pins left the grid: %s' % after )
        session.key( 'ctrl+z' )
        session.wait_idle()
        session.key( 'ctrl+s' )
        session.wait_idle()
        session.check( pins( session ) == before, 'undo did not put the pins back: %s' % pins( session ) )
        session.key( 'ctrl+y' )
        session.wait_idle()
        session.key( 'ctrl+s' )
        session.wait_idle()
        session.check( pins( session ) == after, 'redo did not repeat the edit: %s' % pins( session ) )
        session.key( 'ctrl+a' )
        session.wait_idle()
        session.key( reverse_keys )
        session.wait_idle()
        session.key( 'ctrl+s' )
        session.wait_idle()
        session.check( pins( session ) == before, 'the edit back did not put the pins back: %s' % pins( session ) )

    return scenario


def copy_pins( session ):
    """Where the pins of the sheet's own copy of symbol G are in the saved schematic."""
    text = read( session.project_path )
    start = text.index( '(symbol "T:G"' )

    # To the parenthesis which closes it: where the other symbols' copies are in the file is not fixed
    depth = 0

    for end in range( start, len( text ) ):
        depth += { '(': 1, ')': -1 }.get( text[end], 0 )

        if depth == 0:
            break

    block = text[start:end]
    found = re.findall( r'\(pin passive line\s*\(at ([-\d.]+) ([-\d.]+) [-\d.]+\)', block )
    return sorted( ( float( x ), float( y ) ) for x, y in found )


def save_all_from_schematic_copy( session ):
    """Save All writes a symbol opened from the schematic back to it, and the symbol's tab loses its unsaved mark."""
    schematic = session.window_id
    before = copy_pins( session )
    open_symbol_editor( session, SYMBOL_R2, 'ctrl+e' )
    canvas_x, canvas_y, _, _ = session.canvas_rectangle()
    tab_strip = ( canvas_x, canvas_y - TAB_STRIP_HEIGHT, TAB_STRIP_WIDTH, TAB_STRIP_HEIGHT )

    session.key( 'ctrl+a' )
    session.wait_idle()
    session.key( 'F8' )
    session.wait_idle()
    marked = session.capture( 'tab_unsaved', tab_strip )
    session.key( 'F11' )
    session.wait_idle()
    saved = session.capture( 'tab_saved', tab_strip )

    session.window_id = schematic
    session.raise_window( schematic )
    session.focus( schematic )
    session.wait_idle()
    save( session )
    after = copy_pins( session )
    session.check( len( after ) == 2 and after != before,
                   'Save All did not write the symbol to the schematic: %s' % after )
    session.check( session.pictures_differ( marked, saved ), 'the tab kept its unsaved mark' )


SCENARIOS = {
    'table_from_schematic_copy': table_from_schematic_copy,
    'table_embed_discarded': table_embed_discarded,
    'table_embed_applied': table_embed_applied,
    'justify_then_turn': justify_then_turn,
    'symbol_turn': pins_on_grid( 'F8', 'F9' ),
    'symbol_turn_clockwise': pins_on_grid( 'F9', 'F8' ),
    'symbol_mirror': pins_on_grid( 'F10', 'F10' ),
    'save_all_from_schematic_copy': save_all_from_schematic_copy,
}


def extra_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'sch.InteractiveEdit.editTextAndGraphics\tF6\nsch.SymbolLibraryControl.showLibraryFieldsTable\tF7\n'
                      'sch.InteractiveEdit.rotateCCW\tF8\nsch.InteractiveEdit.rotateCW\tF9\n'
                      'sch.InteractiveEdit.mirrorH\tF10\ncommon.Control.saveAll\tF11\n' )

    session.start_editor( 'sch', is_infobar_shown = False, project_file = 'sch_edits.kicad_sch' )
    SCENARIOS[arguments.scenario]( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'sch_edits', extra_arguments, demo = 'sch_edits' ) )

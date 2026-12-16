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
Copy Component and Move Component in the symbol editor (#303, P6a), through Altium's Destination Library dialog. The
case adds a second library, bench, to its copy of the demo (a small library file and a row in the project's library
table), then opens the demo's 74LS125 in the symbol editor as ui_symbol_models_panel does.

- T M moves 74LS125 to bench: the dialog opens with OK disabled (picture), bench is chosen (picture), Return takes it,
  and Move's confirmation (picture) is answered Yes. bench's file on disk then holds 74LS125, and the demo's library,
  left to be saved, still does on disk. Captured: the left column, the SCH Library panel listing bench.
- T Y copies it back to the demo's library, the only other library offered. Save All (F L) then writes both, and both
  files hold 74LS125: without the copy, the demo's library would be saved without it, as the move removed it.
"""
import os
import sys
import time

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor
from case_sch_library_panel import LEFT_COLUMN

# The Document Path column below its header, in a Destination Library picture's own coordinates: it shows the case's
# scratch directory, which differs from run to run. The name column is 260 wide when its heading fits, as on CI, so the
# path column starts at 271; the right and bottom edges are the dialog's, less its margins and its buttons.
PATH_COLUMN_LEFT, PATH_COLUMN_TOP = 271, 36
PATH_COLUMN_RIGHT_MARGIN, PATH_COLUMN_BOTTOM_MARGIN = 11, 56


def path_column_mask( region ):
    width, height = region[2], region[3]
    return ( PATH_COLUMN_LEFT, PATH_COLUMN_TOP, width - PATH_COLUMN_RIGHT_MARGIN - PATH_COLUMN_LEFT,
             height - PATH_COLUMN_BOTTOM_MARGIN - PATH_COLUMN_TOP )
SYMBOL = '74LS125'
BENCH = 'bench'
DEMO_LIBRARY = 'pic_programmer.kicad_sym'

BENCH_LIBRARY = '''(kicad_symbol_lib
\t(version 20241209)
\t(generator "kicad_symbol_editor")
\t(generator_version "9.0")
\t(symbol "BENCH_PART"
\t\t(exclude_from_sim no)
\t\t(in_bom yes)
\t\t(on_board yes)
\t\t(property "Reference" "U" (at 0 3.81 0) (effects (font (size 1.27 1.27))))
\t\t(property "Value" "BENCH_PART" (at 0 -3.81 0) (effects (font (size 1.27 1.27))))
\t\t(property "Footprint" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
\t\t(property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
\t\t(property "Description" "A part the case's bench library starts with" (at 0 0 0)
\t\t\t(effects (font (size 1.27 1.27)) (hide yes)))
\t\t(symbol "BENCH_PART_1_1"
\t\t\t(rectangle (start -2.54 2.54) (end 2.54 -2.54) (stroke (width 0.254) (type default)) (fill (type none)))
\t\t)
\t\t(embedded_fonts no)
\t)
)
'''


def add_bench_library( session ):
    """Give the session's copy of the demo a second library, bench, before the editor reads the library tables."""
    copy_demo = session.copy_demo

    def copy_with_bench():
        directory = copy_demo()

        with open( os.path.join( directory, BENCH + '.kicad_sym' ), 'w', encoding = 'utf-8' ) as library:
            library.write( BENCH_LIBRARY )

        table_path = os.path.join( directory, 'sym-lib-table' )

        with open( table_path, encoding = 'utf-8' ) as table:
            text = table.read().rstrip()

        session.check( text.endswith( ')' ), "the demo's sym-lib-table does not end with a parenthesis" )
        row = '  (lib (name "%s")(type "KiCad")(uri "${KIPRJMOD}/%s.kicad_sym")(options "")(descr ""))\n' % ( BENCH,
                                                                                                          BENCH )

        with open( table_path, 'w', encoding = 'utf-8' ) as table:
            table.write( text[:-1] + row + ')\n' )

        session.project_directory = directory
        return directory

    session.copy_demo = copy_with_bench


def library_path( session, file_name ):
    return os.path.join( session.project_directory, file_name )


def library_holds( session, file_name, symbol ):
    with open( library_path( session, file_name ), encoding = 'utf-8' ) as library:
        return ( '(symbol "%s"' % symbol ) in library.read()


def choose_only_destination( session, picture ):
    """
    Wait for the Destination Library dialog, take its picture with OK disabled, choose the one library under
    "Schematic Library Documents" with the keys (Down to the heading, Down to the library), take its picture with OK
    enabled, and take it with Return.
    """
    dialog = session.wait_for_window( r'^Destination Library$' )
    session.wait_idle()
    region = session.window_geometry( dialog )
    masks = ( path_column_mask( region ), )
    session.check_picture( picture, region, masks = masks )

    session.key( 'Down', window = dialog )
    session.key( 'Down', window = dialog )
    session.wait_idle()
    session.check_picture( picture + '_chosen', region, masks = masks )
    session.key( 'Return', window = dialog )


def wait_for_save( session, file_name, before ):
    """Wait until a library file has been written again since before, its modification time."""
    harness.wait_for( lambda: os.path.getmtime( library_path( session, file_name ) ) != before,
                      30 * harness.TIME_SCALE, '%s to be saved' % file_name, interval = 0.25 )


def case( session, arguments ):
    add_bench_library( session )
    open_symbol_editor( session )

    bench_file = BENCH + '.kicad_sym'
    bench_saved = os.path.getmtime( library_path( session, bench_file ) )

    # Move: the destination is saved with the symbol before the source lets it go
    session.key( 't', 'm' )
    choose_only_destination( session, 'move_destination' )

    confirmation = session.wait_for_window( r'^Confirmation$' )
    session.wait_idle()
    session.check_picture( 'move_confirmation', session.window_geometry( confirmation ) )
    session.key( 'Return', window = confirmation )

    wait_for_save( session, bench_file, bench_saved )
    session.check( library_holds( session, bench_file, SYMBOL ), 'bench was saved without %s after the move' % SYMBOL )
    session.check( library_holds( session, DEMO_LIBRARY, SYMBOL ),
                   "the demo's library lost %s on disk: Move leaves the source to be saved" % SYMBOL )

    session.raise_window( session.window_id )
    session.move( 1500, 950 )
    session.wait_idle()
    session.check_picture( 'left_column_after_move', LEFT_COLUMN )

    # Copy it back, then Save All: the demo's library is written with it only if the copy put it there
    session.key( 't', 'y' )
    choose_only_destination( session, 'copy_destination' )
    session.wait_idle()

    demo_saved = os.path.getmtime( library_path( session, DEMO_LIBRARY ) )
    time.sleep( 1.1 )  # a file system that keeps whole seconds would otherwise see no new time
    session.raise_window( session.window_id )
    session.key( 'f', 'l' )
    wait_for_save( session, DEMO_LIBRARY, demo_saved )
    session.check( library_holds( session, DEMO_LIBRARY, SYMBOL ),
                   "the demo's library was saved without %s: Copy Component did not put it back" % SYMBOL )
    session.check( library_holds( session, bench_file, SYMBOL ), 'bench lost %s when it was copied' % SYMBOL )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'destination_library' ) )

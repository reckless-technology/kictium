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
Edits made through the board editor's dialogs must not be lost (#1163): a global change to the vias' annular rings and
the linking of the board's footprints to the library they were exported to can be undone, and a sublayer's specification
frequency is saved to that sublayer.  Each scenario edits the board_lost_work project and reads what it saved.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# In the "Edit Track & Via Properties" dialog
ANNULAR_RINGS_CHOICE = ( 890, 654 )
APPLY_AND_CLOSE = ( 976, 789 )

# In the "Export Footprints" dialog
LIBRARY_ROW = ( 560, 382 )
UPDATE_LINKS = ( 510, 632 )
EXPORT_OK = ( 1051, 670 )

# In "Board Setup"
PHYSICAL_STACKUP_PAGE = ( 411, 276 )
STACKUP_SCROLL_FROM = ( 780, 718 )
STACKUP_SCROLL_TO = ( 1320, 718 )
SECOND_SUBLAYER_FREQUENCY = ( 1060, 497 )
BOARD_SETUP_OK = ( 1272, 799 )


def save( session ):
    session.key( 'ctrl+s' )
    session.wait_no_title( r'^\*', 15 )

    with open( os.path.join( session.project_directory, 'board_lost_work.kicad_pcb' ), 'r' ) as handle:
        return handle.read()


def via_of( text ):
    return re.search( r'\(via\s.*?\(uuid "[^"]+"\)', text, re.DOTALL ).group( 0 )


def annular_rings( session ):
    """A change to the annular rings alone, which alters no size, is one undo step."""
    before = via_of( save( session ) )
    session.key( 'F6' )
    session.wait_idle()
    # The third choice of "Via annular rings", then "Apply and Close"
    session.click( *ANNULAR_RINGS_CHOICE )
    session.wait_idle()
    session.key( 'Home', 'Down', 'Down', 'Return', refocus = False )
    session.wait_idle()
    session.click( *APPLY_AND_CLOSE )
    session.wait_idle()
    changed = via_of( save( session ) )
    session.check( changed != before, 'the dialog did not change the via: %s' % changed )
    session.key( 'ctrl+z' )
    session.wait_idle()
    after = via_of( save( session ) )
    session.check( after == before, 'undo did not restore the via: %s' % after )


def export_relink( session ):
    """Linking the board's footprints to the exported ones marks the board modified and can be undone."""
    session.key( 'F7' )
    session.wait_idle()
    session.click( *LIBRARY_ROW )
    session.click( *UPDATE_LINKS )
    session.click( *EXPORT_OK )
    session.wait_idle()
    session.check( session.window_title().startswith( '*' ), 'the board was not marked modified by the new links' )
    linked = save( session )
    session.check( linked.count( '(footprint "Placeable:Pad"' ) == 3, 'the footprints were not linked' )
    session.key( 'ctrl+z' )
    session.wait_idle()
    after = save( session )
    session.check( after.count( '(footprint "Test:Pad"' ) == 3, 'undo did not restore the links' )


def sublayer_frequency( session ):
    """A specification frequency typed in Hz into a sublayer's row is that sublayer's, not the first one's."""
    session.key( 'F8' )
    session.wait_idle()
    session.click( *PHYSICAL_STACKUP_PAGE )
    session.wait_idle()
    # The frequency column is right of what the dialog shows at first
    session.drag( *STACKUP_SCROLL_FROM, *STACKUP_SCROLL_TO )
    session.wait_idle()
    session.click( *SECOND_SUBLAYER_FREQUENCY )
    session.key( 'ctrl+a', '7', '0', '0', refocus = False )
    session.click( *BOARD_SETUP_OK )
    session.wait_idle()
    frequencies = re.findall( r'\(spec_frequency ([^)]+)\)', save( session ) )
    session.check( frequencies == [ '500', '700' ], 'the sublayers saved the frequencies %s' % frequencies )


SCENARIOS = { 'annular_rings': annular_rings, 'export_relink': export_relink,
              'sublayer_frequency': sublayer_frequency }


def extra_arguments( parser ):
    parser.add_argument( '--scenario', choices = sorted( SCENARIOS ), required = True )


def case( session, arguments ):
    # Keys for the commands the scenarios need
    keys = os.path.join( session.config_home, session._version_directory(), 'user.kictium.hotkeys' )
    os.makedirs( os.path.dirname( keys ), exist_ok = True )

    with open( keys, 'w' ) as handle:
        handle.write( 'pcb.GlobalEdit.editTracksAndVias\tF6\npcb.EditorControl.exportFootprints\tF7\n'
                      'pcb.EditorControl.boardSetup\tF8\n' )

    session.start_editor( 'pcb', project_file = 'board_lost_work.kicad_pcb' )
    SCENARIOS[arguments.scenario]( session )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'board_lost_work', extra_arguments, demo = 'board_lost_work' ) )

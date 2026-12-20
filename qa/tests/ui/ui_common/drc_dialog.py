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
The Design Rule Checker dialog, driven in its own coordinates: writing the rules a case checks against,
and running the check.
"""

import os

import kicad_ui_harness as harness

DIALOG_TITLE = r'^Design Rule Checker \[(mil|mm|in)\]$'

GRID_FIRST_ROW_Y = 52
GRID_ROW_HEIGHT = 31

RUN_CHECK = ( 101, -25 )

# One resistor's neighborhood: a rule on the whole board hits the checker's per-kind limit, and which violations are
# reported then depends on thread timing
RULES = ( '(version 1)\n(rule big_clearance\n  (constraint clearance (min 100mil))\n'
          '  (condition "A.memberOfFootprint(\'R14\') || B.memberOfFootprint(\'R14\')"))\n' )

# For a case whose rule is wider than one resistor's neighborhood: the pours are not refilled, which is slow and flags
# the pours themselves against the rule
EDITOR_SETTINGS = { 'DRC': { 'refill_zones': False } }


class Checker:
    """The open dialog: clicks and pictures in the dialog's own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( DIALOG_TITLE ), 15, 'the checker' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def row_y( self, number ):
        return GRID_FIRST_ROW_Y + ( number - 1 ) * GRID_ROW_HEIGHT

    def picture( self, name ):
        # The pointer rests on blank ground, so no tool tip or hover is in the picture
        self.session.move( *self.point( 700, 300 ) )
        self.session.wait_idle( self.geometry )
        self.session.check_picture( name, self.geometry )


def write_rules( session ):
    with open( os.path.join( session.project_directory, 'pic_programmer.kicad_dru' ), 'w' ) as rules:
        rules.write( RULES )


def run_check( session ):
    """T D, then Run Design Rule Check...: the dialog goes, the batch runs, and the Messages panel opens."""
    session.key( 't', 'd' )
    checker = Checker( session )
    checker.click( *RUN_CHECK )
    harness.wait_for( lambda: not session.search_windows( DIALOG_TITLE ), 20, 'the checker to close' )

    # The run adds its markers while it goes: wait for the screen to hold still for five seconds
    session.wait_idle( None, timeout = 240, interval = 1.0, equal_captures = 5 )

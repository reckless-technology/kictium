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
The Rule Wizard (design section 4.3, piece R6): `D` `W` opens a wizard of five pages over the PCB editor. The demo is
given a rules file with two clearance rules. The case walks the pages, each captured: the introduction; Choose the Rule
Type, with a name and a comment typed and Clearance chosen; Choose the Rule Scope, with "A Net on a Particular Layer"
and the net GND; Choose the Rule Priority, with the new rule at 1, moved down one place and back; and the summary with
"Launch main design rules dialog" ticked. Finish opens the rules editor on the new rule (captured); Apply writes the
rules file, which then holds the rule last in the file (priority 1) with its condition and its layer.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from ui_common import rules_editor as editor_case

WIZARD_TITLE = r'^Rule Wizard$'

RULES = '''(version 1)

(rule "Clearance_HV"
\t(constraint clearance (min 0.5mm))
\t(condition "A.hasNetclass('HV')"))

(rule "Clearance_Wide"
\t(constraint clearance (min 0.3mm)))
'''

# Positions in the wizard's window: negative numbers are from the right and the bottom edge
NEXT = ( -148, -27 )
BACK = ( -250, -27 )
NAME_FIELD = ( 200, 76 )
COMMENT_FIELD = ( 200, 110 )
SCOPE_NET_AND_LAYER = ( 90, 175 )
NET_FIELD = ( 400, 98 )
INCREASE = ( 95, -101 )
DECREASE = ( 237, -101 )


class Wizard( editor_case.Editor ):
    """The open wizard: clicks and pictures in its own coordinates."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( WIZARD_TITLE ), 15, 'the Rule Wizard' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcb' )

    rules_path = os.path.join( session.project_directory, 'pic_programmer.kicad_dru' )

    def saved():
        with open( rules_path, 'r' ) as handle:
            return handle.read()

    session.key( 'd', 'w' )
    wizard = Wizard( session )
    wizard.picture( 'introduction' )

    # Choose the Rule Type: the name follows the kind until it is typed over
    wizard.click( *NEXT )
    wizard.picture( 'type' )
    wizard.click( *NAME_FIELD )
    wizard.press( 'ctrl+a' )
    wizard.type_text( 'Rail_Clear' )
    wizard.click( *COMMENT_FIELD )
    wizard.type_text( 'Keep the rail clear' )
    wizard.picture( 'type_filled' )

    # Choose the Rule Scope: a net on a layer asks for both on the same page
    wizard.click( *NEXT )
    wizard.picture( 'scope' )
    wizard.click( *SCOPE_NET_AND_LAYER )
    wizard.click( *NET_FIELD )
    wizard.type_text( 'GND' )
    wizard.picture( 'scope_filled' )

    # Choose the Rule Priority: the new rule is at 1, goes down one place and comes back
    wizard.click( *NEXT )
    wizard.picture( 'priority' )
    wizard.click( *DECREASE )
    wizard.picture( 'priority_decreased' )
    wizard.click( *INCREASE )
    wizard.picture( 'priority_increased' )

    # The summary, with the main dialog to be launched
    wizard.click( *NEXT )
    wizard.picture( 'summary' )

    # Nothing is written by the wizard: Finish opens the editor on the new rule
    session.check( editor_case.rule_names( saved() ) == [ 'Clearance_HV', 'Clearance_Wide' ],
                   'the file changed before the editor was applied' )
    wizard.click( *NEXT )
    harness.wait_for( lambda: not session.search_windows( WIZARD_TITLE ), 10, 'the wizard to close' )

    editor = editor_case.Editor( session )
    editor.picture( 'editor' )
    editor.click( *editor_case.APPLY )
    harness.wait_for( lambda: 'Rail_Clear' in saved(), 15, 'Apply to write the rules' )

    text = saved()
    names = editor_case.rule_names( text )

    session.check( names == [ 'Clearance_HV', 'Clearance_Wide', 'Rail_Clear' ], 'the saved rules are %r' % names )
    session.check( re.search( r'\(layer "F\.Cu"\)', text.split( '(rule Rail_Clear' )[1] ) is not None,
                   'the new rule has no layer clause' )
    session.check( "A.NetName == 'GND'" in text.split( '(rule Rail_Clear' )[1], 'the new rule has no net condition' )
    session.check( 'Keep the rail clear' in text, 'the comment was not written' )
    session.check( text.startswith( RULES.rstrip() ), 'the rules that were there changed' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rule_wizard' ) )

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
The links the pages of limits and defaults make to the rules that also set a value (#768). The Design Rules dialog is
not a paged dialog, so the links that once showed a page of Board Setup did nothing. Each is clicked in the dialog, and
what it shows is checked against what the person gets by selecting the same node in the tree by hand: the right-hand
side of the dialog (the table, the page of a rule or the page of settings) is the same picture, and it is not the
picture the link was clicked in. The tree and the whole dialog are captured too.

The "Also on the ... page" icon beside the mask expansion (Solder Mask/Paste) and the spoke count (Board Minimums)
shows the kind's node: Solder Mask Expansion and Polygon Connect Style. On Board Minimums the badge beside the
minimum clearance lists what also sets it; its entries show the rule of the file in its page (Clearance_Wide), the
value of a net class in its row (POWER), and the "Edit on the Clearance page" link the kind's node.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_rules_editor import Editor, DIALOG_TITLE, RULES, CANCEL, TREE_X
from case_rules_settings import open_page

# From the dialog's top left corner
MASK_EXPANSION_LINK = ( 582, 154 )
MASK_WEB_WIDTH_LINK = ( 582, 191 )
SPOKE_COUNT_LINK = ( 1066, 254 )
MINIMUM_CLEARANCE_BADGE = ( 610, 91 )

# The entries of the badge's popup, which hangs under the badge
POPUP_RULE = ( 653, 168 )
POPUP_NET_CLASS = ( 634, 251 )
POPUP_EDIT_ON_PAGE = ( 727, 285 )

# The right-hand side of the dialog, above its buttons: the table, a rule's page or a page of settings
RIGHT_SIDE = ( 255, 0, 1065, 890 )


class Scenario:
    """One click, and what it must show."""

    def __init__( self, session ):
        self.session = session
        self.editor = None

    def open( self, page ):
        self.session.key( 'd', 'r' )
        self.editor = Editor( self.session )
        open_page( self.editor, page )

    def right_side( self, name ):
        left, top, _, _ = self.editor.geometry
        x, y, width, height = RIGHT_SIDE

        # The pointer rests on blank ground, so no hover is in the picture
        self.session.move( *self.editor.point( 900, 285 ) )
        return self.session.capture( name, ( left + x, top + y, width, height ) )

    def close( self ):
        self.editor.click( *CANCEL )
        harness.wait_for( lambda: not self.session.search_windows( DIALOG_TITLE ), 10, 'the editor to close' )

    def select_by_hand( self, search, row, name ):
        """What selecting a node in the tree shows: the dialog opened again, the node found and clicked."""
        self.session.key( 'd', 'r' )
        self.editor = Editor( self.session )
        self.editor.click( 130, 25 )
        self.editor.press( 'ctrl+a' )
        self.editor.type_text( search )
        self.session.wait_idle( self.editor.geometry )
        self.editor.click( TREE_X + 40, self.editor.tree_row( row ) )
        picture = self.right_side( name )
        self.close()
        return picture

    def check_link( self, name, page, steps, search, row ):
        """Click through steps on a page, then check the right side changed and matches the node selected by hand."""
        self.open( page )
        before = self.right_side( name + '_before' )

        for point in steps:
            self.editor.click( *point )

        shown = self.right_side( name + '_shown' )
        self.session.check( self.session.pictures_differ( before, shown ),
                            '%s: the click left the page as it was' % name )
        self.session.check_picture( name, self.editor.geometry )
        self.close()

        by_hand = self.select_by_hand( search, row, name + '_by_hand' )
        self.session.check( not self.session.pictures_differ( shown, by_hand ),
                            '%s: the link shows something other than %r in the tree' % ( name, search ) )


def case( session, arguments ):
    original_copy = session.copy_demo

    def copy_with_rules():
        directory = original_copy()

        with open( os.path.join( directory, 'pic_programmer.kicad_dru' ), 'w' ) as handle:
            handle.write( RULES )

        return directory

    session.copy_demo = copy_with_rules
    session.start_editor( 'pcb' )

    scenario = Scenario( session )

    # The "Also on the ... page" icons: a kind's node, as the tree shows it
    scenario.check_link( 'mask_expansion_link', 'Mask/Paste', [ MASK_EXPANSION_LINK ], 'Solder Mask Expansion', 3 )
    scenario.check_link( 'mask_web_width_link', 'Mask/Paste', [ MASK_WEB_WIDTH_LINK ], 'Minimum Solder Mask Sliver', 3 )
    scenario.check_link( 'spoke_count_link', 'Board Minimums', [ SPOKE_COUNT_LINK ], 'Polygon Connect Style', 3 )

    # The entries of a value's overriding rules: a rule of the file, a net class's value, and the kind's page
    scenario.check_link( 'overriding_rule', 'Board Minimums', [ MINIMUM_CLEARANCE_BADGE, POPUP_RULE ],
                         'Clearance_Wide', 4 )
    scenario.check_link( 'overriding_net_class', 'Board Minimums', [ MINIMUM_CLEARANCE_BADGE, POPUP_NET_CLASS ],
                         'Clearance_POWER', 4 )
    scenario.check_link( 'overriding_edit_on_page', 'Board Minimums', [ MINIMUM_CLEARANCE_BADGE, POPUP_EDIT_ON_PAGE ],
                         'Clearance', 3 )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'rules_links' ) )

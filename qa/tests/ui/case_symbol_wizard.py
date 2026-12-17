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
The symbol editor's Symbol Wizard (#303, P7), Altium's Tools > Symbol Wizard (T B). The case opens the demo's 74LS125
as ui_symbol_editor_menus does, then:

- T B opens the wizard: Number of Pins 4 and Dual in-line, the four pins numbered 1 to 4, Input, Left, Left, Right,
  Right, and the preview of the body they make (picture);
- Esc asks, as Altium's Cancel does, "Do you want to place the changes?" (picture), and No closes both, placing
  nothing.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor


def case( session, arguments ):
    open_symbol_editor( session )

    session.key( 't', 'b' )
    wizard = session.wait_for_window( r'^Symbol Wizard$' )
    session.wait_idle()
    session.check_picture( 'symbol_wizard', session.window_geometry( wizard ) )

    session.key( 'Escape', window = wizard )
    question = session.wait_for_window( r'^Confirm$' )
    session.wait_idle()
    session.check_picture( 'symbol_wizard_cancel_question', session.window_geometry( question ) )

    session.key( 'alt+n', window = question )
    harness.wait_for( lambda: session.find_window( r'^Symbol Wizard$' ) is None, 10 * harness.TIME_SCALE,
                      'No to close the Symbol Wizard' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'symbol_wizard' ) )

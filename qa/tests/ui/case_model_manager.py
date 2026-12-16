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
The symbol editor's Model Manager (#303, P6b), Altium's Tools > Model Manager. The case opens the demo's 74LS125 in the
symbol editor as ui_symbol_models_panel does, then T A opens the dialog. Captured: the dialog as it opens (the Mask,
the demo library's symbols with 74LS125 chosen, its models and the preview under them, Close), and again with the mask
"bc*", which keeps BC237 and BC307. Esc closes it.
"""
import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
from case_symbol_editor_menus import open_symbol_editor


def case( session, arguments ):
    open_symbol_editor( session )

    session.key( 't', 'a' )
    dialog = session.wait_for_window( r'^Model Manager$' )
    session.wait_idle()
    region = session.window_geometry( dialog )
    session.check_picture( 'model_manager', region )

    # The Mask has the focus as the dialog opens; typed over its "*", it lists only the names it matches
    opened = session.capture( 'model_manager_opened', region )
    session.key( 'ctrl+a', 'b', 'c', 'asterisk', window = dialog )
    session.wait_for_change( region, opened )
    session.wait_idle()
    session.check_picture( 'model_manager_masked', region )

    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( r'^Model Manager$' ) is None, 10 * harness.TIME_SCALE,
                      'Esc to close the Model Manager' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'model_manager' ) )

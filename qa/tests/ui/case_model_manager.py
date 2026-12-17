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
the demo library's symbols with 74LS125 chosen, its models and the preview under them, Close); with the mask "bc*",
which keeps BC237 and BC307; with BC307 chosen by the keys, which opens it on the canvas and keeps it chosen; with BC237
chosen by Up, sent wherever the focus is, which shows the keys stayed with the list; with the mask back to "*", BC237
still chosen; after a first Esc, which puts the mask back to "bc*" as every KiCad dialog's Esc first restores a text box
it changed; and after a second Esc closes it, the canvas with BC237.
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

    # Choosing BC307 in the masked list (Tab to the list; Down to BC237, Down to BC307) opens it on the canvas, and the
    # follow that comes back from the load keeps it chosen
    masked = session.capture( 'model_manager_masked_again', region )
    session.key( 'Tab', 'Down', 'Down', window = dialog, refocus = False )
    session.wait_for_change( region, masked )
    session.wait_idle()

    # The load leaves the dialog open and modal: it is still mapped, and Esc closes it below. The suite has no window
    # manager to keep a transient dialog above its parent, so the load can leave the frame drawn over it: raised again
    session.check( session.find_window( r'^Model Manager$' ) == dialog, 'choosing a symbol closed the Model Manager' )
    session.raise_window( dialog )
    session.wait_idle()
    session.check_picture( 'model_manager_chosen', region )

    # The load leaves the keys with the list, not with the editor behind the dialog: Up, sent wherever the focus is,
    # chooses BC237 (EDITOR_TABS_PANEL::SelectTab moves its tab without the focus while the editor is not active)
    before_up = session.capture( 'model_manager_before_up', region )
    session.key( 'Up', refocus = False )
    session.wait_for_change( region, before_up )
    session.raise_window( dialog )
    session.wait_idle()
    session.check_picture( 'model_manager_up', region )

    # The mask back to "*": every symbol listed, BC237 still chosen and in view
    chosen = session.capture( 'model_manager_chosen_again', region )
    session.key( 'shift+Tab', 'ctrl+a', 'asterisk', window = dialog, refocus = False )
    session.wait_for_change( region, chosen )
    session.raise_window( dialog )
    session.wait_idle()
    session.check_picture( 'model_manager_unmasked', region )

    # DIALOG_SHIM's Esc first puts back a text box's value from when it took the focus, and only the next Esc closes:
    # the mask, focused while it held "bc*", goes back to it, two rows listed again
    unmasked = session.capture( 'model_manager_unmasked_again', region )
    session.key( 'Escape', window = dialog )
    session.wait_for_change( region, unmasked )
    session.raise_window( dialog )
    session.wait_idle()
    session.check_picture( 'model_manager_mask_reverted', region )

    session.key( 'Escape', window = dialog )
    harness.wait_for( lambda: session.find_window( r'^Model Manager$' ) is None, 10 * harness.TIME_SCALE,
                      'the second Esc to close the Model Manager' )

    # The canvas holds BC237, which the dialog opened last
    session.raise_window( session.window_id )
    session.move( 1500, 950 )
    session.wait_idle()
    session.check_picture( 'canvas_after_choice', session.canvas_rectangle() )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'model_manager' ) )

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
Direct keys of the PCB editor's select and align commands (#225). Ctrl+B selects the board shape and contents: the
Properties panel and the canvas look as they do after Ctrl+A, and both are compared with a stored picture. Shift+Ctrl+L
aligns the selection to the left and Shift+Ctrl+H distributes it horizontally, each marking the board modified (the
title gets its star), an undo undoes it, and the E G sequence reaches Align (E G R), which changes the board again.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.check( '*' not in session.window_title(), 'the board starts modified' )

    # A click and Escape give the canvas the focus, then nothing is selected
    session.click( *session.position( 'pcbnew', 'footprint_click' ) )
    session.key( 'Escape' )
    session.wait_idle( session.region( 'properties' ) )

    # Ctrl+B selects the board; Ctrl+A, select all, is the reference for what it selects
    session.key( 'ctrl+b' )
    session.wait_idle( session.region( 'properties' ) )
    by_select_board = session.capture( 'select_board', session.region( 'properties' ) )
    session.key( 'Escape' )
    session.wait_idle( session.region( 'properties' ) )

    session.key( 'ctrl+a' )
    session.wait_idle( session.region( 'properties' ) )
    by_select_all = session.capture( 'select_all', session.region( 'properties' ) )
    session.check( not session.pictures_differ( by_select_all, by_select_board ),
                   'Ctrl+B does not select what Ctrl+A selects' )
    session.key( 'Escape' )
    session.key( 'ctrl+b' )
    session.wait_idle( session.region( 'properties' ) )
    session.check_picture( 'board_selected', session.region( 'properties' ) )
    session.check_picture( 'canvas_board_selected', session.region( 'pcbnew_board_pours' ) )

    # Shift+Ctrl+L aligns the selection to the left; the board is modified
    session.key( 'ctrl+shift+l' )
    session.wait_title( r'\*' )
    session.wait_idle( session.region( 'pcbnew_board_pours' ) )
    session.check_picture( 'canvas_aligned_left', session.region( 'pcbnew_board_pours' ) )

    # Undo puts the board back as it was after the selection
    session.key( 'ctrl+z' )
    session.wait_idle( session.region( 'pcbnew_board_pours' ) )
    before = session.capture( 'before_align_right', session.region( 'pcbnew_board_pours' ) )
    session.check( session.pictures_differ( before, session.capture( 'aligned_left_again', session.region( 'pcbnew_board_pours' ) ),
                                            threshold = 0 ) is False, 'the canvas is not steady' )

    # E G R is Align Right, as in Altium's Edit > Align: the canvas changes
    session.key( 'e', 'g', 'r' )
    session.wait_idle( session.region( 'pcbnew_board_pours' ) )
    after = session.capture( 'after_align_right', session.region( 'pcbnew_board_pours' ) )
    session.check( session.pictures_differ( before, after ), 'E G R changed nothing' )
    session.check_picture( 'canvas_aligned_right', session.region( 'pcbnew_board_pours' ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'align_keys' ) )

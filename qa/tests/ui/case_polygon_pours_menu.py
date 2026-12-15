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
Tools > Polygon Pours (T G): the typed-key submenu with live counts in its captions, in Altium's order: Polygon Manager;
Shelve, Restore; Repour Selected, Repour All, Repour Violating Polygons, Repour Modified, with a separator after each
group. With no pour the entries that have nothing to act on are greyed (Repour Violating stays greyed, as no DRC marker
names a pour in this case; its count is a unit test); after a pour is placed it counts one (and one modified); Shelve (T G H) hides it, and the
menu then offers one to restore; Restore (T G E) brings it back unpoured, drawn as a pattern that differs from a poured
pour by luminance and by pattern, never by hue alone; Repour Modified (T G O) pours it, in one undo step. Repour All
(T G A) and Repour Selected (T G R) leave a poured pour as it is. A Polygon Pour Cutout (P Y) placed inside the pour is
pictured.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 36, 205, 984, 600 )
CORNERS = ( ( 300, 300 ), ( 600, 300 ), ( 600, 500 ), ( 300, 500 ) )
CUTOUT_CORNERS = ( ( 380, 350 ), ( 520, 350 ), ( 520, 450 ), ( 380, 450 ) )
POINTER = ( 450, 650 )
# the popup is drawn at the pointer
MENU_REGION = ( 440, 640, 420, 290 )
POINTER_MASK = ( 330, 385, 170, 120 )
# time for the pending sequence's popup after the keys
POPUP_DELAY = 0.8


def show_menu( session, name, baseline ):
    """Type T G, wait for the popup and check it."""
    session.move( *POINTER )
    session.key( 't', 'g' )
    session.wait_for_change( MENU_REGION, baseline )
    session.wait_idle( MENU_REGION )
    session.check_picture( name, MENU_REGION )


def case( session, arguments ):
    session.start_editor( 'pcb' )

    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    empty = session.capture( 'empty', MENU_REGION )

    # no pour yet: every entry has nothing to act on
    show_menu( session, 'menu_no_pours', empty )
    session.key( 'Escape' )
    session.wait_idle( MENU_REGION )

    # place one pour (it is poured at once), and end placement with a second right-click
    session.key( 'p', 'g' )

    for corner in CORNERS:
        session.click( *corner )

    session.click( *CORNERS[2], button = 3 )
    session.click( *CORNERS[0], button = 3 )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    poured = session.capture( 'poured', BOARD_REGION )
    show_menu( session, 'menu_one_poured', session.capture( 'poured_menu_base', MENU_REGION ) )
    session.key( 'Escape' )
    session.wait_idle( MENU_REGION )

    # shelve: the pour is gone from the picture, and the menu offers it for restoring
    session.key( 't', 'g', 'h' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    shelved = session.capture( 'shelved_state', BOARD_REGION )
    session.check( session.pictures_differ( poured, shelved, masks = ( POINTER_MASK, ) ), 'shelving hides the pour' )
    session.check_picture( 'shelved', BOARD_REGION, masks = ( POINTER_MASK, ) )
    show_menu( session, 'menu_shelved', session.capture( 'shelved_menu_base', MENU_REGION ) )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )

    # restore: back unpoured, drawn as modified, and the menu counts it
    session.key( 't', 'g', 'e' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    restored = session.capture( 'restored_state', BOARD_REGION )
    session.check( session.pictures_differ( shelved, restored, masks = ( POINTER_MASK, ) ), 'restoring shows the pour' )
    session.check_picture( 'restored_modified', BOARD_REGION, masks = ( POINTER_MASK, ) )
    show_menu( session, 'menu_modified', session.capture( 'modified_menu_base', MENU_REGION ) )
    session.key( 'Escape' )
    session.wait_idle( BOARD_REGION )

    # repour modified: the pour is poured again, and differs from the modified picture
    session.key( 't', 'g', 'o' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    repoured = session.capture( 'repoured', BOARD_REGION )
    session.check( session.pictures_differ( restored, repoured, masks = ( POINTER_MASK, ) ),
                   'a repour changes the modified pattern to a pour' )

    # Repour Modified is one undo step: a single Ctrl+Z puts the modified pattern back
    session.key( 'ctrl+z' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    undone = session.capture( 'undone', BOARD_REGION )
    # a redraw's anti-aliasing moves a few dozen edge pixels; the repour itself changes most of the board
    session.check( not session.pictures_differ( restored, undone, threshold = 100, masks = ( POINTER_MASK, ) ),
                   'one undo takes back the whole repour' )

    # repour again after the undo, for what follows
    session.key( 't', 'g', 'o' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    repoured = session.capture( 'repoured_again', BOARD_REGION )

    # Repour All (T G A) leaves the poured pour as it is
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    again = session.capture( 'repoured_all', BOARD_REGION )
    session.check( not session.pictures_differ( repoured, again, masks = ( POINTER_MASK, ) ),
                   'Repour All leaves a poured pour as it is' )

    # Repour Selected (T G R): select the pour by a click inside it, then repour it
    session.click( 450, 300 )
    session.wait_idle( BOARD_REGION )
    session.key( 't', 'g', 'r' )
    session.wait_idle( BOARD_REGION )
    session.key( 'Escape' )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    selected = session.capture( 'repoured_selected', BOARD_REGION )
    session.check( session.pictures_differ( again, selected, masks = ( POINTER_MASK, ) ),
                   'the selected pour is drawn selected' )

    # a cutout inside the pour: four corners and a right-click close it, a second right-click ends placement
    session.key( 'Escape' )
    session.key( 'p', 'y' )

    for corner in CUTOUT_CORNERS:
        session.click( *corner )

    session.click( *CUTOUT_CORNERS[2], button = 3 )
    session.click( *CUTOUT_CORNERS[0], button = 3 )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    session.key( 't', 'g', 'a' )
    session.wait_idle( BOARD_REGION )
    session.move( *POINTER )
    session.wait_idle( BOARD_REGION )
    cutout = session.capture( 'cutout_state', BOARD_REGION )
    session.check( session.pictures_differ( again, cutout, masks = ( POINTER_MASK, ) ), 'the cutout is on the board' )
    session.check_picture( 'cutout', BOARD_REGION, masks = ( POINTER_MASK, ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'polygon_pours_menu' ) )

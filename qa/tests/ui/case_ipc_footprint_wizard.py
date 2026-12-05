#!/usr/bin/env python3
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation; either version 3 of the License, or (at your option) any later
# version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
# details.
#
# You should have received a copy of the GNU General Public License along with this program.  If not, see
# <http://www.gnu.org/licenses/>.
"""
The IPC Compliant Footprint Wizard (#303, piece 2): Tools > IPC Compliant Footprint Wizard (T Z) in the footprint editor.
The case walks its five pages for a small outline package, each captured: the welcome; Select Component Type, with its
table of families and the picture; the dimensions of a SOIC with their picture, edited to a 14-pin package; the density
level and options with the Most level chosen; and the preview. Finish adds the footprint to the open library: the
library's directory then holds the footprint, with its fourteen pads.
"""

import os
import re
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import footprint_editor_session as editor

WIZARD_TITLE = r'^IPC Compliant Footprint Wizard$'
NAME = 'SOIC-14_3.9x8.65mm_P1.27mm_Most'

# The footprint editor's canvas, with the new footprint open
EDITOR_REGION = ( 292, 70, 784, 840 )


NEXT = ( -50, -25 )
BACK = ( -165, -25 )
CHIP_ROW = ( 60, 81 )
SOIC_ROW = ( 60, 106 )
QFN_ROW = ( 60, 131 )
QFP_ROW = ( 60, 156 )
PINS_FIELD = ( 200, 71 )
MOST_LEVEL = ( 60, 94 )
BODY_LENGTH_MINIMUM = ( 200, 170 )
BODY_LENGTH_MAXIMUM = ( 317, 170 )


class Wizard:
    """The open wizard: clicks and pictures in its own coordinates (negative numbers are from the right and bottom)."""

    def __init__( self, session ):
        self.session = session
        self.window = harness.wait_for( lambda: session.search_windows( WIZARD_TITLE ), 20, 'the wizard' )[0]
        session.wait_idle( None )
        self.geometry = session.window_geometry( self.window )

    def point( self, x, y ):
        left, top, width, height = self.geometry
        return left + ( x if x >= 0 else width + x ), top + ( y if y >= 0 else height + y )

    def click( self, x, y ):
        self.session.click( *self.point( x, y ) )
        self.session.wait_idle( self.geometry )

    def picture( self, name ):
        self.session.move( *self.point( 5, 5 ) )
        self.session.wait_idle( self.geometry )
        if os.environ.get( 'EXPLORE' ):
            self.session.capture( name, self.geometry )
        else:
            self.session.check_picture( name, self.geometry )

    def type_text( self, text ):
        names = { '_': 'underscore', ' ': 'space', '.': 'period', '-': 'minus' }
        self.session.key( *[ names.get( character, character ) for character in text ], window = self.window,
                          refocus = False )

    def press( self, *keys ):
        self.session.key( *keys, window = self.window )
        self.session.wait_idle( self.geometry )


def case( session, arguments ):
    editor.open_footprint_editor( session )

    # Select the project library, so that Finish adds to it
    session.click( *editor.FOOTPRINT_ROWS['TO-92'] )
    session.wait_idle()

    session.key( 't', 'z' )
    wizard = Wizard( session )
    wizard.picture( 'welcome' )
    wizard.click( *NEXT )
    wizard.picture( 'type' )

    # Each family's picture on the type page, and its dimensions page with the letters
    for name, row in ( ( 'chip', CHIP_ROW ), ( 'qfn', QFN_ROW ), ( 'qfp', QFP_ROW ), ( 'soic', SOIC_ROW ) ):
        wizard.click( *row )
        wizard.picture( 'type_' + name )
        wizard.click( *NEXT )
        wizard.picture( 'dimensions_' + name )

        if name != 'soic':
            wizard.click( *BACK )

    # Seven pins on each side make a 14-pin package, with the longer body of one
    wizard.click( *PINS_FIELD )
    wizard.press( 'ctrl+a' )
    wizard.type_text( '7' )
    wizard.click( *BODY_LENGTH_MINIMUM )
    wizard.press( 'ctrl+a' )
    wizard.type_text( '8.55' )
    wizard.click( *BODY_LENGTH_MAXIMUM )
    wizard.press( 'ctrl+a' )
    wizard.type_text( '8.75' )
    wizard.picture( 'dimensions_edited' )
    wizard.click( *NEXT )
    wizard.picture( 'options' )

    # The Most density level changes the fillet goals, the courtyard excess and the name
    wizard.click( *MOST_LEVEL )
    wizard.picture( 'options_most' )
    wizard.click( *NEXT )
    wizard.picture( 'preview' )

    # Finish adds the footprint to the library of the footprint that was chosen, and opens it in the editor
    library = os.path.join( session.project_directory, 'libs', 'pic_programmer_fp.pretty' )
    path = os.path.join( library, NAME + '.kicad_mod' )

    session.check( not os.path.exists( path ), 'the footprint was in the library before Finish' )
    wizard.click( *NEXT )
    harness.wait_for( lambda: not session.search_windows( WIZARD_TITLE ), 15, 'the wizard to close' )
    harness.wait_for( lambda: os.path.exists( path ), 30, 'the footprint to be saved in the library' )
    session.wait_idle()
    session.move( 30, 960 )
    session.wait_idle()

    if os.environ.get( 'EXPLORE' ):
        session.capture( 'editor', ( 0, 0, 1600, 1000 ) )
    else:
        session.check_picture( 'editor', EDITOR_REGION )

    with open( path, 'r' ) as handle:
        text = handle.read()

    pads = re.findall( r'\(pad "(\d+)" smd roundrect', text )

    session.check( pads == [ str( number ) for number in range( 1, 15 ) ], 'the pads are %r' % pads )
    session.check( len( re.findall( r'\(layer "F\.CrtYd"\)', text ) ) == 12, 'the courtyard is not twelve lines' )
    session.check( '(layer "F.SilkS")' in text and '(layer "F.Fab")' in text, 'the silkscreen or the fabrication layer is empty' )
    session.check( 'IPC-7351 most' in text, 'the description does not say the level' )

    # The pad is the Most level's: 2.25 long (Zmax 7.3 less Gmin 2.8, halved) and 0.65 wide
    session.check( re.search( r'\(at -2\.525 [-\d.]+\)\s*\(size 2\.25 0\.65\)', text ) is not None,
                   'pad 1 is not 2.25 x 0.65 mm at x = -2.525' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'ipc_footprint_wizard' ) )

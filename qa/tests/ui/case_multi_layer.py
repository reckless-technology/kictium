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
# <https://www.gnu.org/licenses/>.
"""
Through-hole pads, through vias and pour clearances in the Kictium 2D presets (#199). The test board has two through-hole
pads and three vias on a two-layer board under a pour on both layers. Under Kictium Transparent 2D the pads and vias
are drawn in the theme's Multi-Layer color (#C0C0C0) with a hole of their own (a pad's #004848, a via's #403100, Altium's #009190 and #816200 darkened), a via
is a ring round its hole, and the pour is cut back round them to the board color. The same board in a stock theme
(KiCad Default) is drawn as stock KiCad draws it, and its picture was taken before the change.

Without pixels the case checks the luminance of the Multi-Layer color against its neighbors, since the Multi-Layer gray
beside copper and the holes beside the gray must differ by luminance and not by hue; the ratios are printed.
"""

import os
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

BOARD_REGION = ( 35, 105, 985, 800 )

# Points on the zoomed-to-fit test board, in pixels of the board region's picture (found by looking at it)
PAD_RING = ( 240, 336 )     # the ring of the through-hole pad J1-1, away from its label
PAD_HOLE = ( 262, 340 )     # its hole
VIA_RING = ( 712, 539 )     # the ring of the through via beside the lower track
VIA_HOLE = ( 707, 525 )     # its hole
TOP_COPPER = ( 200, 525 )   # a top-layer track

# What Transparent 2D draws there, measured from the picture. The pad and via are Altium's Multi-Layer #C0C0C0 at the
# object opacity (0.80) on each copper layer it reaches over the pour, the holes are the pad holes #009190 and the via
# holes #816200, and the track is the top copper #FF0000 at 0.85
EXPECTED = {
    'pad ring': ( PAD_RING, ( 190, 185, 190 ) ),
    'pad hole': ( PAD_HOLE, ( 38, 95, 96 ) ),
    'via ring': ( VIA_RING, ( 191, 178, 180 ) ),
    'via hole': ( VIA_HOLE, ( 85, 71, 34 ) ),
    'top copper': ( TOP_COPPER, ( 230, 4, 11 ) ),
}

# The least luminance ratio (WCAG 2) a drawn ring may have against its hole. The themes' hole colors are Altium's darkened
# to reach it, since the pictures are judged by luminance (docs/reckless/altium-style.md, #199)
MINIMUM_RATIO = 3.0


def pixel_at( session, point ):
    """The color at a point of the board region's picture."""
    return session.pixel( BOARD_REGION[0] + point[0], BOARD_REGION[1] + point[1] )


def relative_luminance( color ):
    """WCAG 2 relative luminance of an ( red, green, blue ), 0 to 255."""
    def linear( channel ):
        channel /= 255.0
        return channel / 12.92 if channel <= 0.04045 else ( ( channel + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = ( linear( channel ) for channel in color )
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast_ratio( first, second ):
    high, low = sorted( ( relative_luminance( first ), relative_luminance( second ) ), reverse = True )
    return ( high + 0.05 ) / ( low + 0.05 )


def case( session, arguments ):
    extra_editor = None

    if arguments.theme == 'stock':
        # the profile's first-run theme is only applied once, so mark it applied or it replaces the stock theme
        extra_editor = { 'appearance': { 'color_theme': '_builtin_default', 'altium_color_theme_applied': True } }

    session.start_editor( 'pcbnew', is_infobar_shown = False, project_file = 'multi_layer.kicad_pcb',
                          extra_editor = extra_editor )
    session.wait_idle()
    session.check_picture( 'board', BOARD_REGION )

    if arguments.theme == 'stock':
        # Stock KiCad draws a through-hole pad in its copper layers' colors with a dark hole: the ring is no gray
        ring = pixel_at( session, PAD_RING )
        session.check( max( ring ) - min( ring ) > 60, 'the stock pad ring should be copper colored, it is %s' % ( ring, ) )
        return

    for name, ( point, expected ) in EXPECTED.items():
        actual = pixel_at( session, point )
        session.check( all( abs( a - e ) <= 12 for a, e in zip( actual, expected ) ),
                       '%s should be about %s, it is %s' % ( name, expected, actual ) )

    pad_ring, pad_hole = pixel_at( session, PAD_RING ), pixel_at( session, PAD_HOLE )
    via_ring, via_hole = pixel_at( session, VIA_RING ), pixel_at( session, VIA_HOLE )
    copper = pixel_at( session, TOP_COPPER )

    ratios = {
        'pad ring / pad hole': contrast_ratio( pad_ring, pad_hole ),
        'via ring / via hole': contrast_ratio( via_ring, via_hole ),
    }

    for name, ratio in ratios.items():
        print( 'contrast %-24s %.2f' % ( name, ratio ) )
        session.check( ratio >= MINIMUM_RATIO, '%s has luminance ratio %.2f, under %.1f' % ( name, ratio, MINIMUM_RATIO ) )

    # Against top copper, for the record
    print( 'contrast pad ring / top copper   %.2f' % contrast_ratio( pad_ring, copper ) )
    print( 'contrast via ring / top copper   %.2f' % contrast_ratio( via_ring, copper ) )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'multi_layer',
                                lambda parser: parser.add_argument( '--theme', required = True,
                                                                    choices = ( 'preset', 'stock' ) ),
                                demo = 'multi_layer' ) )

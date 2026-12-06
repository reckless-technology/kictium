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
A locked bottom-side footprint's overlay (a ring and its reference text) over a top-layer pour, under Kictium
Transparent 2D (#232). The overlay must come out at the theme's arithmetic, 0.85 of the bottom overlay color over the
pour, and not lightened by a locked-item shadow, and there must be no pale box behind the text: a pixel inside the text's
box but clear of its strokes shows the bare pour.
"""

import os
import re
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

# Screen positions on the zoomed-to-fit test board in the 1600x1000 window
RING_PIXEL = ( 528, 408 )        # on the bottom overlay's ring, over the pour
TEXT_REGION = ( 400, 560, 240, 150 )    # the reference text and the pour around it: x, y, width, height
POUR_PIXEL = ( 600, 300 )        # the pour alone

# Kictium Transparent 2D: the overlay (128, 128, 0) at 85 % over whatever the pour shows
OVERLAY_COLOR = ( 128, 128, 0 )
OVERLAY_ALPHA = 0.85

# Allowed distance of a drawn luminance from the arithmetic, in levels of 255. Antialiasing and the 8-bit rounding of
# the pour and the overlay stay within 3; a locked-item shadow (the cause of #232) moved the overlay by more than 40.
TOLERANCE = 4


def luminance( color ):
    """The Rec. 709 luma of an ( red, green, blue ), 0 to 255. Judged by luminance, never by hue."""
    red, green, blue = color
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def pixels( path, region ):
    """Every ( red, green, blue ) of a rectangle of a picture."""
    x, y, width, height = region
    text = subprocess.run( [ 'convert', path, '-crop', '%dx%d+%d+%d' % ( width, height, x, y ), '+repage', '-depth', '8',
                             'txt:-' ], capture_output = True, text = True, check = True ).stdout
    return [ tuple( int( value ) for value in match )
             for match in re.findall( r'\( *(\d+), *(\d+), *(\d+)', text ) ]


def overlay_over( under ):
    """What the theme's arithmetic gives for the overlay over a pixel of the pour."""
    return tuple( OVERLAY_ALPHA * overlay + ( 1 - OVERLAY_ALPHA ) * below
                  for overlay, below in zip( OVERLAY_COLOR, under ) )


def case( session, arguments ):
    # The test board has no old-format bar to close
    session.start_editor( 'pcbnew', is_infobar_shown = False, project_file = 'back_overlay.kicad_pcb' )
    session.check( session.read_editor_settings( 'pcbnew' )['appearance']['color_theme'] == '_builtin_kictium_transparent_2d',
                   'the editor did not start in Kictium Transparent 2D' )

    picture = session.capture( 'overlay', ( 0, 0, 1600, 1000 ) )
    pour = pixels( picture, POUR_PIXEL + ( 1, 1 ) )[0]
    pour_luminance = luminance( pour )
    overlay_luminance = luminance( overlay_over( pour ) )

    # The ring: the theme's arithmetic, not lightened
    ring = pixels( picture, RING_PIXEL + ( 1, 1 ) )[0]
    session.check( abs( luminance( ring ) - overlay_luminance ) <= TOLERANCE,
                   'the ring over the pour has luminance %.1f (%s), the theme gives %.1f over a pour of %s'
                   % ( luminance( ring ), ring, overlay_luminance, pour ) )

    # The text: its strokes reach the overlay's luminance, and nothing around them is lighter than the lighter of the
    # pour and the overlay, which a box of background color or a wash would be. The grid's few dots are lighter and
    # darker than both, so a small share is allowed.
    region = [ luminance( color ) for color in pixels( picture, TEXT_REGION ) ]
    lower, upper = sorted( ( pour_luminance, overlay_luminance ) )
    stroke = sum( 1 for value in region if abs( value - overlay_luminance ) <= TOLERANCE )
    session.check( stroke >= 100,
                   'only %d pixels of the text region have the overlay luminance %.1f (the text, drawn too light?)'
                   % ( stroke, overlay_luminance ) )
    lighter = sum( 1 for value in region if value > upper + TOLERANCE )
    session.check( lighter <= 0.02 * len( region ),
                   '%d of %d pixels in the text region are lighter than %.1f (a box or a wash behind the text)'
                   % ( lighter, len( region ), upper ) )
    bare = sum( 1 for value in region if abs( value - pour_luminance ) <= TOLERANCE )
    session.check( bare > 0.7 * len( region ),
                   'only %d of %d pixels around the text show the bare pour: a box behind it' % ( bare, len( region ) ) )

    session.check_picture( 'overlay_over_pour', TEXT_REGION )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'back_overlay', demo = 'back_overlay' ) )

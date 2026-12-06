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
The layer tab menu's Highlight (#221), measured by luminance because hue is what some viewers cannot use.

Highlight is the high contrast display in its hidden mode (the other layers not drawn) with the chosen layer made
active. (The dimmed mode was measured first: 1.48 for the bottom layer, too little.) The demo board draws
its top layer's tracks in pure red and its bottom layer's in pure blue. The pixels that are pure red (the top layer) and
pure blue (the bottom layer) before anything is highlighted are found once; after Highlight on a tab, the mean luminance
(Rec. 709 weights) of each set is read again. The highlighted layer must keep its luminance and must come out at least
3 times as bright as the other layer's pixels, for the bottom layer, whose blue is the darker color by luminance
(0.07 against the red's 0.21) and so the hard case, as well as for the top layer. Highlight chosen again on the
highlighted layer puts the display back as it was.
"""

import os
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness
import layer_tab_menu_steps as steps

MINIMUM_RATIO = 3.0


def convert( *arguments ):
    return subprocess.run( [ 'convert' ] + list( arguments ), check = True, capture_output = True ).stdout.decode()


def pixel_mask( picture, red, green, blue, path ):
    """A black and white picture with white where the pixel is this pure color"""
    convert( picture, '-fx', 'abs(r-%d)<0.02&&abs(g-%d)<0.02&&abs(b-%d)<0.02' % ( red, green, blue ), '-colorspace', 'Gray',
             path )
    return path


def mean_luminance( picture, mask ):
    """The mean luminance, 0 to 1, of the pixels of a picture that the mask selects"""
    selected = float( convert( mask, '-format', '%[fx:mean]', 'info:' ) )
    weighted = float( convert( picture, '-fx', '0.2126*r+0.7152*g+0.0722*b', mask, '-compose', 'Multiply', '-composite',
                               '-format', '%[fx:mean]', 'info:' ) )
    return weighted / selected


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    # below the heads-up display, which has a swatch of the active layer's color and a last line that names what is
    # under the pointer (so it is not part of a comparison); the region follows the canvas's top edge
    region = harness.CanvasTop( 35, 215, 985, 405 )
    baseline = session.capture( 'baseline', region )

    red_mask = pixel_mask( baseline, 1, 0, 0, os.path.join( session.work_dir, 'red.png' ) )
    blue_mask = pixel_mask( baseline, 0, 0, 1, os.path.join( session.work_dir, 'blue.png' ) )
    red_before = mean_luminance( baseline, red_mask )
    blue_before = mean_luminance( baseline, blue_mask )
    session.check( red_before > 0.2 and blue_before > 0.06, 'the demo board has no pure red and blue pixels to measure' )
    print( 'luminance before: top layer %.3f, bottom layer %.3f' % ( red_before, blue_before ) )

    def highlight( tab, name ):
        before = session.capture( 'before_' + name, region )
        steps.open_tab_menu( session, tab )
        steps.choose( session, 'highlight' )
        session.move( *session.position( 'pcbnew', 'canvas_center' ) )
        session.wait_for_change( region, before )
        return session.capture( name, region )

    # the bottom layer, the darker color
    bottom = highlight( 'bottom_copper_tab', 'bottom_highlighted' )
    blue_own = mean_luminance( bottom, blue_mask )
    red_other = mean_luminance( bottom, red_mask )
    print( 'bottom layer highlighted: own %.3f, other %.3f, ratio %.2f' % ( blue_own, red_other, blue_own / max( red_other, 0.001 ) ) )
    session.check( blue_own >= 0.95 * blue_before, 'the highlighted bottom layer lost luminance' )
    session.check( blue_own >= MINIMUM_RATIO * red_other, 'the highlighted bottom layer is not %.1f times as bright as the '
                   'other (top) layer (%.3f against %.3f)' % ( MINIMUM_RATIO, blue_own, red_other ) )
    session.check_picture( 'bottom_highlighted', region )

    # the top layer
    top = highlight( 'front_copper_tab', 'top_highlighted' )
    red_own = mean_luminance( top, red_mask )
    blue_other = mean_luminance( top, blue_mask )
    print( 'top layer highlighted: own %.3f, other %.3f, ratio %.2f' % ( red_own, blue_other, red_own / max( blue_other, 0.001 ) ) )
    session.check( red_own >= 0.95 * red_before, 'the highlighted top layer lost luminance' )
    session.check( red_own >= MINIMUM_RATIO * blue_other, 'the highlighted top layer is not %.1f times as bright as the '
                   'other (bottom) layer (%.3f against %.3f)' % ( MINIMUM_RATIO, red_own, blue_other ) )
    session.check_picture( 'top_highlighted', region )

    # choosing it again on the highlighted layer takes the highlight off
    top = session.capture( 'top_state', region )
    steps.open_tab_menu( session, 'front_copper_tab' )
    steps.choose( session, 'highlight' )
    session.move( *session.position( 'pcbnew', 'canvas_center' ) )
    session.wait_for_change( region, top )
    restored = session.capture( 'restored', region )
    session.check( not session.pictures_differ( restored, baseline, threshold = 100 ),
                   'Highlight chosen again does not give the board back' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'layer_highlight' ) )

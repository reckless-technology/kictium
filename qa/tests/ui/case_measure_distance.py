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
Measure Distance (Ctrl+M), issue 302: the prompts in the status bar and the heads-up display, the distance line while
the end point moves (in the current unit first, and in the other after Q), the result box after the second click, the
tags that stay on the board until Shift+C, and the command asking for a start point again until the right button ends
it. The tags' colors are read from the screen (the commonest pixel color near each palette color) and their
luminance contrast measured: the line and the dimensions must differ from each other, and from the canvas, by at least
3:1.
"""

import os
import subprocess
import sys

sys.path.insert( 0, os.path.dirname( os.path.abspath( __file__ ) ) )

import kicad_ui_harness as harness

HUD_REGION = harness.CanvasTop( 38, 108, 700, 130 )
BOX_TITLE = r'^Measure Distance'

START = ( 500, 400 )
MIDWAY = ( 560, 440 )
END = ( 640, 480 )
EMPTY_CANVAS = ( 900, 850 )
# the tags and what is around them; the cursor's crosshair, which reaches across the canvas, is clear of it
TAG_REGION = ( 400, 320, 360, 260 )

# the Kictium palette's cream ink (the line tag) and grayed text (the dimension tags), which the tags take on a dark
# canvas (kiplatform/reckless_palette.h)
INK = ( 0xe8, 0xdc, 0xc8 )
DISABLED_TEXT = ( 0x78, 0x72, 0x6a )

MINIMUM_BETWEEN_TAGS = 3.0
MINIMUM_AGAINST_CANVAS = 3.0


def luminance( color ):
    def linear( channel ):
        value = channel / 255.0
        return value / 12.92 if value <= 0.04045 else ( ( value + 0.055 ) / 1.055 ) ** 2.4

    red, green, blue = ( linear( channel ) for channel in color )
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast( first, second ):
    one, two = luminance( first ), luminance( second )
    return ( max( one, two ) + 0.05 ) / ( min( one, two ) + 0.05 )


def count_near( path, color, tolerance = 14 ):
    """How many pixels of a picture are within the tolerance, per channel, of a color."""
    raw = subprocess.run( [ 'convert', path, '-depth', '8', 'rgb:-' ], check = True, capture_output = True ).stdout
    count = 0

    for offset in range( 0, len( raw ) - 2, 3 ):
        if (    abs( raw[offset] - color[0] ) <= tolerance
            and abs( raw[offset + 1] - color[1] ) <= tolerance
            and abs( raw[offset + 2] - color[2] ) <= tolerance ):
            count += 1

    return count


def dominant_near( path, color, tolerance = 14 ):
    """The commonest exact pixel color of a picture among those within the tolerance of a color, or None."""
    raw = subprocess.run( [ 'convert', path, '-depth', '8', 'rgb:-' ], check = True, capture_output = True ).stdout
    counts = {}

    for offset in range( 0, len( raw ) - 2, 3 ):
        pixel = ( raw[offset], raw[offset + 1], raw[offset + 2] )

        if all( abs( pixel[channel] - color[channel] ) <= tolerance for channel in range( 3 ) ):
            counts[pixel] = counts.get( pixel, 0 ) + 1

    return max( counts, key = counts.get ) if counts else None


def close_box( session ):
    box = session.wait_for_window( BOX_TITLE )
    session.wait_idle()
    session.key( 'Return', window = box )
    harness.wait_for( lambda: not session.search_windows( BOX_TITLE ), 10, 'the result box to close' )
    session.wait_idle()


def case( session, arguments ):
    session.start_editor( 'pcbnew' )
    session.move( *EMPTY_CANVAS )
    session.wait_idle()
    canvas_color = session.pixel( *EMPTY_CANVAS )
    plain = session.capture( 'plain', TAG_REGION )

    # The prompt, in the display and in the status bar
    session.key( 'ctrl+m' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'prompt_hud', HUD_REGION )
    session.check_picture( 'prompt_status', session.region( 'pcbnew_tool_message' ) )

    # The first click asks for the end point, and the display adds the distance while it moves
    session.click( *START )
    session.carry( START, MIDWAY )
    session.check_picture( 'moving_hud', HUD_REGION )
    session.check_picture( 'moving_status', session.region( 'pcbnew_tool_message' ) )

    # Q changes the unit the distance is said in first, and back
    session.key( 'q' )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'moving_hud_mils', HUD_REGION )
    session.key( 'q' )
    session.wait_idle( HUD_REGION )

    # The second click makes the box with the three distances, and the command asks for a start point again
    session.carry( MIDWAY, END )
    session.click( *END )
    box = session.wait_for_window( BOX_TITLE )
    session.wait_idle()
    geometry = session.window_geometry( box )
    session.check_picture( 'box', geometry )
    close_box( session )
    session.move( *EMPTY_CANVAS )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'repeat_hud', HUD_REGION )

    # The tags stay on the board: a yellow line with a tag, two cyan dimensions
    tagged = session.capture( 'tagged', TAG_REGION )
    session.check( session.pictures_differ( plain, tagged ), 'the measurement left nothing on the board' )
    session.check_picture( 'tags', TAG_REGION )

    line_pixels = count_near( tagged, INK )
    dimension_pixels = count_near( tagged, DISABLED_TEXT )
    session.check( line_pixels >= 20, 'the line tag has %d pixels of the palette ink' % line_pixels )
    session.check( dimension_pixels >= 20, 'the dimension tags have %d pixels of the palette grayed text'
                   % dimension_pixels )

    # What is on the screen, not the constants: the commonest color of each tag
    line_color = dominant_near( tagged, INK )
    dimension_color = dominant_near( tagged, DISABLED_TEXT )
    session.check( line_color is not None and dimension_color is not None, 'a tag color could not be read' )
    between = contrast( line_color, dimension_color )
    against_line = contrast( line_color, canvas_color )
    against_dimension = contrast( dimension_color, canvas_color )
    print( 'tag contrast: line %s, dimensions %s, line:dimensions %.2f, line:canvas %.2f, dimensions:canvas %.2f '
           '(canvas %s)' % ( line_color, dimension_color, between, against_line, against_dimension, canvas_color ) )
    session.check( between >= MINIMUM_BETWEEN_TAGS, 'the two tags differ by %.2f:1 in luminance' % between )
    session.check( against_line >= MINIMUM_AGAINST_CANVAS, 'the line tag has %.2f:1 against the canvas' % against_line )
    session.check( against_dimension >= MINIMUM_AGAINST_CANVAS, 'the dimension tags have %.2f:1 against the canvas'
                   % against_dimension )

    # The right button ends the command and takes the prompt away; the tags stay
    session.click( *EMPTY_CANVAS, button = 3 )
    session.wait_idle( HUD_REGION )
    session.check_picture( 'ended_hud', HUD_REGION )
    ended = session.capture( 'ended', TAG_REGION )
    session.check( session.pictures_differ( plain, ended ), 'ending the command took the tags away' )
    session.check( count_near( ended, INK ) >= 20 and count_near( ended, DISABLED_TEXT ) >= 20,
                   'ending the command changed the colors of the tags' )

    # Shift+C takes them away
    session.key( 'shift+c' )
    session.wait_idle( TAG_REGION )
    cleared = session.capture( 'cleared', TAG_REGION )
    session.check( not session.pictures_differ( plain, cleared ),
                   'Shift+C did not clear the tags' )


if __name__ == '__main__':
    sys.exit( harness.run_case( case, 'measure_distance' ) )
